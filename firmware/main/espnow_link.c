#include "espnow_link.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "led.h"
#include "settings.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define ESPNOW_ANNOUNCE_MS 500
#define ESPNOW_TASK_MS 100
#define ESPNOW_KEY_LEN 16

static const char *TAG = APP_LOG_TAG;

static const uint8_t k_broadcast[ESP_NOW_ETH_ALEN] = {0xFF, 0xFF, 0xFF,
                                                      0xFF, 0xFF, 0xFF};

static bool s_active = false;
static bool s_pairing = false;
static bool s_has_peer = false;
static bool s_broadcast_added = false;
static bool s_has_p1 = false;
static espnow_role_t s_role = ESPNOW_ROLE_NONE;
static uint8_t s_own_mac[ESP_NOW_ETH_ALEN];
static uint8_t s_peer_mac[ESP_NOW_ETH_ALEN];
static uint8_t s_key[ESPNOW_KEY_LEN];
static uint8_t s_channel = 1;
static uint16_t s_seq = 0;

// Pending pairing state on the meter side. The meter generates the key and
// keeps it here until the inverter confirms receipt.
static bool s_pending_valid = false;
static uint8_t s_pending_peer[ESP_NOW_ETH_ALEN];
static uint8_t s_pending_key[ESPNOW_KEY_LEN];

static p1_sink_fn s_p1_sink = NULL;
static TaskHandle_t s_task = NULL;
static SemaphoreHandle_t s_lock = NULL;
static espnow_status_t s_status;

static int64_t s_pair_deadline_ms = 0;
static int64_t s_last_announce_ms = 0;

// Pairing frames are handled in the link task, not in the Wi-Fi callback: the
// ESP-NOW/NVS APIs are not meant to be called from that callback.
typedef enum {
  PAIR_EVT_ANNOUNCE,
  PAIR_EVT_RESPONSE,
  PAIR_EVT_CONFIRM,
} pair_event_type_t;

typedef struct {
  pair_event_type_t type;
  uint8_t mac[ESP_NOW_ETH_ALEN];
  uint8_t target_mac[ESP_NOW_ETH_ALEN];
  uint8_t key[ESPNOW_KEY_LEN];
  uint32_t nonce;
  uint8_t role;
  uint8_t flags;
} pair_event_t;

static QueueHandle_t s_pair_queue = NULL;

static void mac_to_str(const uint8_t mac[ESP_NOW_ETH_ALEN], char out[18]) {
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2],
           mac[3], mac[4], mac[5]);
}

static bool str_to_mac(const char *text, uint8_t out[ESP_NOW_ETH_ALEN]) {
  unsigned int value[6];
  if (!text ||
      sscanf(text, "%x:%x:%x:%x:%x:%x", &value[0], &value[1], &value[2],
             &value[3], &value[4], &value[5]) != 6) {
    return false;
  }
  for (int i = 0; i < 6; i++) {
    if (value[i] > 0xFF) {
      return false;
    }
    out[i] = (uint8_t)value[i];
  }
  return true;
}

static int hex_nibble(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

static bool hex_to_bytes(const char *hex, uint8_t *out, size_t len) {
  if (!hex || strlen(hex) != len * 2) {
    return false;
  }
  for (size_t i = 0; i < len; i++) {
    int hi = hex_nibble(hex[i * 2]);
    int lo = hex_nibble(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) {
      return false;
    }
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

static void bytes_to_hex(const uint8_t *in, size_t len, char *out) {
  static const char k_hex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < len; i++) {
    out[i * 2] = k_hex[in[i] >> 4];
    out[i * 2 + 1] = k_hex[in[i] & 0x0F];
  }
  out[len * 2] = '\0';
}

static esp_err_t add_peer(const uint8_t mac[ESP_NOW_ETH_ALEN],
                          const uint8_t *lmk, bool encrypt) {
  esp_now_peer_info_t peer = {0};
  memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
  peer.channel = s_channel;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = encrypt;
  if (encrypt && lmk) {
    memcpy(peer.lmk, lmk, ESPNOW_KEY_LEN);
  }

  esp_err_t err = esp_now_add_peer(&peer);
  if (err == ESP_ERR_ESPNOW_EXIST) {
    esp_now_del_peer(mac);
    err = esp_now_add_peer(&peer);
  }
  return err;
}

static void add_broadcast_peer(void) {
  if (s_broadcast_added) {
    return;
  }
  if (add_peer(k_broadcast, NULL, false) == ESP_OK) {
    s_broadcast_added = true;
  } else {
    ESP_LOGW(TAG, "Could not add ESP-NOW broadcast peer");
  }
}

static void remove_broadcast_peer(void) {
  if (!s_broadcast_added) {
    return;
  }
  esp_now_del_peer(k_broadcast);
  s_broadcast_added = false;
}

static void finish_pairing(const uint8_t peer[ESP_NOW_ETH_ALEN],
                           const uint8_t key[ESPNOW_KEY_LEN]) {
  char peer_str[18];
  char key_hex[ESPNOW_KEY_LEN * 2 + 1];
  mac_to_str(peer, peer_str);
  bytes_to_hex(key, ESPNOW_KEY_LEN, key_hex);

  xSemaphoreTake(s_lock, portMAX_DELAY);
  memcpy(s_peer_mac, peer, ESP_NOW_ETH_ALEN);
  memcpy(s_key, key, ESPNOW_KEY_LEN);
  s_has_peer = true;
  s_pairing = false;
  s_pending_valid = false;
  s_status.paired = true;
  s_status.pairing = false;
  memcpy(s_status.peer_mac, peer, ESP_NOW_ETH_ALEN);
  snprintf(s_status.peer_str, sizeof(s_status.peer_str), "%s", peer_str);
  xSemaphoreGive(s_lock);

  remove_broadcast_peer();
  led_status_clear("espnow.pairing");
  esp_now_set_pmk(s_key);
  add_peer(s_peer_mac, s_key, true);

  // Persist the pairing so it survives a reboot.
  cJSON *patch = cJSON_CreateObject();
  if (patch) {
    cJSON_AddStringToObject(patch, "espnowPeer", peer_str);
    cJSON_AddStringToObject(patch, "espnowKey", key_hex);
    settings_set_pending(patch);
    settings_commit_and_save();
    cJSON_Delete(patch);
  }

  led_style_t paired = {
      .r = 0,
      .g = 255,
      .b = 0,
      .pattern = LED_PATTERN_DOUBLE_BLINK,
      .period_ms = 600,
      .duty = 50,
  };
  led_status_set_for("espnow.paired", LED_PRIO_CRITICAL, &paired, 3000);

  ESP_LOGI(TAG, "Paired with %s", peer_str);
}

void espnow_link_start_pairing(void) {
  if (!s_active || !s_lock) {
    return;
  }

  bool already = false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  already = s_pairing;
  if (!already) {
    s_pairing = true;
    s_pending_valid = false;
    s_status.pairing = true;
    s_pair_deadline_ms = esp_timer_get_time() / 1000 +
                         (int64_t)CONFIG_ESPNOW_PAIR_TIMEOUT_SEC * 1000;
    s_last_announce_ms = 0;
  }
  xSemaphoreGive(s_lock);

  if (!already) {
    add_broadcast_peer();
    led_status_set_color("espnow.pairing", LED_PRIO_CRITICAL, 160, 0, 255,
                         LED_PATTERN_BREATHE, 1200);
    ESP_LOGI(TAG, "Pairing window open (%d s)",
             CONFIG_ESPNOW_PAIR_TIMEOUT_SEC);
  }
}

void espnow_link_stop_pairing(void) {
  if (!s_lock) {
    return;
  }

  bool was_pairing = false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  was_pairing = s_pairing;
  s_pairing = false;
  s_pending_valid = false;
  s_status.pairing = false;
  xSemaphoreGive(s_lock);

  if (was_pairing) {
    remove_broadcast_peer();
    led_status_clear("espnow.pairing");
    ESP_LOGI(TAG, "Pairing window closed");
  }
}

static void send_cb(const esp_now_send_info_t *tx_info,
                    esp_now_send_status_t status) {
  (void)tx_info;
  int64_t now = esp_timer_get_time() / 1000;

  if (!s_lock) {
    return;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_status.tx_count++;
  s_status.last_tx_ms = now;
  s_status.last_tx_ok = (status == ESP_NOW_SEND_SUCCESS);
  if (status != ESP_NOW_SEND_SUCCESS) {
    s_status.tx_fail++;
  }
  xSemaphoreGive(s_lock);
}

static void recv_cb(const esp_now_recv_info_t *info, const uint8_t *data,
                    int len) {
  if (!info || !data || len <= 0 || !s_lock) {
    return;
  }

  espnow_packet_t pkt;
  if (!espnow_packet_decode(data, (size_t)len, &pkt)) {
    ESP_LOGW(TAG, "Dropped invalid ESP-NOW packet (%d bytes)", len);
    return;
  }

  int64_t now = esp_timer_get_time() / 1000;
  bool pairing;
  espnow_role_t role;
  bool has_peer;
  uint8_t peer[ESP_NOW_ETH_ALEN];
  p1_sink_fn sink;

  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_status.rx_count++;
  s_status.last_rx_ms = now;
  s_status.rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
  pairing = s_pairing;
  role = s_role;
  has_peer = s_has_peer;
  memcpy(peer, s_peer_mac, ESP_NOW_ETH_ALEN);
  sink = s_p1_sink;
  xSemaphoreGive(s_lock);

  switch (pkt.type) {
  case ESPNOW_PKT_P1:
    if (role == ESPNOW_ROLE_INVERTER && sink) {
      p1_reading_t reading;
      if (espnow_packet_decode_p1(&pkt, &reading)) {
        // Only accept P1 data from the paired meter.
        if (info->src_addr && has_peer &&
            memcmp(info->src_addr, peer, ESP_NOW_ETH_ALEN) == 0) {
          sink(&reading);
        }
      }
    }
    break;

  case ESPNOW_PKT_PAIR_ANNOUNCE:
  case ESPNOW_PKT_PAIR_RESPONSE:
  case ESPNOW_PKT_PAIR_CONFIRM: {
    if (!pairing || !s_pair_queue) {
      break;
    }

    pair_event_t event = {0};
    if (pkt.type == ESPNOW_PKT_PAIR_ANNOUNCE) {
      event.type = PAIR_EVT_ANNOUNCE;
    } else if (pkt.type == ESPNOW_PKT_PAIR_RESPONSE) {
      event.type = PAIR_EVT_RESPONSE;
    } else {
      event.type = PAIR_EVT_CONFIRM;
    }
    memcpy(event.mac, pkt.u.pair.mac, ESP_NOW_ETH_ALEN);
    memcpy(event.target_mac, pkt.u.pair.target_mac, ESP_NOW_ETH_ALEN);
    memcpy(event.key, pkt.u.pair.key, ESPNOW_KEY_LEN);
    event.nonce = pkt.u.pair.nonce;
    event.role = pkt.role;
    event.flags = pkt.flags;
    xQueueSend(s_pair_queue, &event, 0);
    break;
  }

  default:
    break;
  }
}

static void handle_pair_event(const pair_event_t *event) {
  if (!event || !s_lock) {
    return;
  }

  bool pairing;
  bool self_has_p1;
  uint8_t own[ESP_NOW_ETH_ALEN];

  xSemaphoreTake(s_lock, portMAX_DELAY);
  pairing = s_pairing;
  self_has_p1 = s_has_p1;
  memcpy(own, s_own_mac, ESP_NOW_ETH_ALEN);
  xSemaphoreGive(s_lock);

  if (!pairing) {
    return;
  }

  switch (event->type) {
  case PAIR_EVT_ANNOUNCE: {
    bool peer_has_p1 = (event->flags & 0x02) != 0;
    bool self_is_meter;
    if (self_has_p1 != peer_has_p1) {
      self_is_meter = self_has_p1;
    } else {
      // Neither/both nodes have P1 data: use MAC order only to pick who
      // generates the pairing key. The operational role is dynamic and is set
      // by the P1 source based on fresh local data.
      self_is_meter = memcmp(own, event->mac, ESP_NOW_ETH_ALEN) < 0;
    }
    if (!self_is_meter) {
      // The other side generates the key and sends the response.
      break;
    }

    // The key generator. Reuse a pending key when the peer
    // repeats its announce, so both sides converge on one key.
    uint8_t new_key[ESPNOW_KEY_LEN];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_pending_valid &&
        memcmp(s_pending_peer, event->mac, ESP_NOW_ETH_ALEN) == 0) {
      memcpy(new_key, s_pending_key, ESPNOW_KEY_LEN);
    } else {
      esp_fill_random(new_key, ESPNOW_KEY_LEN);
      memcpy(s_pending_peer, event->mac, ESP_NOW_ETH_ALEN);
      memcpy(s_pending_key, new_key, ESPNOW_KEY_LEN);
      s_pending_valid = true;
    }
    xSemaphoreGive(s_lock);

    espnow_packet_t response;
    espnow_packet_init_pair_response(&response, ESPNOW_ROLE_METER, own,
                                     event->mac, event->nonce, new_key);
    esp_now_send(k_broadcast, (const uint8_t *)&response, sizeof(response));
    break;
  }

  case PAIR_EVT_RESPONSE:
    if (event->role == ESPNOW_ROLE_METER &&
        memcmp(event->target_mac, own, ESP_NOW_ETH_ALEN) == 0) {
      espnow_packet_t confirm;
      espnow_packet_init_pair_confirm(&confirm, ESPNOW_ROLE_INVERTER, own,
                                      event->mac, event->nonce);
      esp_now_send(k_broadcast, (const uint8_t *)&confirm, sizeof(confirm));
      finish_pairing(event->mac, event->key);
    }
    break;

  case PAIR_EVT_CONFIRM:
    if (event->role == ESPNOW_ROLE_INVERTER &&
        memcmp(event->target_mac, own, ESP_NOW_ETH_ALEN) == 0) {
      bool valid = false;
      uint8_t confirmed_key[ESPNOW_KEY_LEN];
      xSemaphoreTake(s_lock, portMAX_DELAY);
      if (s_pending_valid &&
          memcmp(s_pending_peer, event->mac, ESP_NOW_ETH_ALEN) == 0) {
        memcpy(confirmed_key, s_pending_key, ESPNOW_KEY_LEN);
        valid = true;
      }
      xSemaphoreGive(s_lock);
      if (valid) {
        finish_pairing(event->mac, confirmed_key);
      }
    }
    break;

  default:
    break;
  }
}

static void espnow_task(void *arg) {
  (void)arg;

  while (1) {
    pair_event_t event;
    while (s_pair_queue &&
           xQueueReceive(s_pair_queue, &event, 0) == pdTRUE) {
      handle_pair_event(&event);
    }

    int64_t now = esp_timer_get_time() / 1000;
    bool pairing = false;
    int64_t deadline = 0;
    int64_t last_announce = 0;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    pairing = s_pairing;
    deadline = s_pair_deadline_ms;
    last_announce = s_last_announce_ms;
    xSemaphoreGive(s_lock);

    if (pairing) {
      if (deadline > 0 && now >= deadline) {
        espnow_link_stop_pairing();
      } else if (last_announce == 0 ||
                 (now - last_announce) >= ESPNOW_ANNOUNCE_MS) {
        espnow_packet_t announce;
        uint8_t own[ESP_NOW_ETH_ALEN];
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(own, s_own_mac, ESP_NOW_ETH_ALEN);
        s_last_announce_ms = now;
        xSemaphoreGive(s_lock);

        espnow_packet_init_pair_announce(&announce, s_role, own,
                                         (uint32_t)now, s_has_p1);
        esp_now_send(k_broadcast, (const uint8_t *)&announce,
                     sizeof(announce));
      }
    }

    vTaskDelay(pdMS_TO_TICKS(ESPNOW_TASK_MS));
  }
}

esp_err_t espnow_link_init(espnow_role_t role, bool start_pairing,
                           bool has_p1) {
  if (s_active) {
    return ESP_OK;
  }
  if (role != ESPNOW_ROLE_METER && role != ESPNOW_ROLE_INVERTER) {
    return ESP_ERR_INVALID_ARG;
  }

  s_lock = xSemaphoreCreateMutex();
  if (!s_lock) {
    return ESP_ERR_NO_MEM;
  }
  s_pair_queue = xQueueCreate(8, sizeof(pair_event_t));
  if (!s_pair_queue) {
    return ESP_ERR_NO_MEM;
  }

  s_role = role;
  s_has_p1 = has_p1;
  s_status.role = role;
  s_channel = (uint8_t)settings_get_int("espnowChannel", 1);
  if (s_channel < 1 || s_channel > 13) {
    s_channel = 1;
  }
  s_status.channel = s_channel;

  esp_netif_init();
  esp_event_loop_create_default();
  // ESP-NOW still needs the station netif even though it never associates.
  esp_netif_create_default_wifi_sta();

  wifi_init_config_t wifi_cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_err_t err = esp_wifi_init(&wifi_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_init failed: %s", esp_err_to_name(err));
    return err;
  }

  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_wifi_set_mode(WIFI_MODE_STA);
  err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(err));
    return err;
  }

  err = esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Could not enable Wi-Fi LR mode: %s", esp_err_to_name(err));
  }
  err = esp_wifi_set_channel(s_channel, WIFI_SECOND_CHAN_NONE);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Could not set ESP-NOW channel %u: %s", s_channel,
             esp_err_to_name(err));
  }
  esp_wifi_set_max_tx_power((int8_t)CONFIG_ESPNOW_TX_POWER);
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_get_mac(WIFI_IF_STA, s_own_mac);

  err = esp_now_init();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_now_init failed: %s", esp_err_to_name(err));
    return err;
  }
  esp_now_register_recv_cb(recv_cb);
  esp_now_register_send_cb(send_cb);

  // Restore a previous pairing.
  const char *peer_text = settings_get_string("espnowPeer", "");
  const char *key_text = settings_get_string("espnowKey", "");
  uint8_t peer[ESP_NOW_ETH_ALEN];
  uint8_t key[ESPNOW_KEY_LEN];
  if (str_to_mac(peer_text, peer) &&
      hex_to_bytes(key_text, key, ESPNOW_KEY_LEN)) {
    memcpy(s_peer_mac, peer, ESP_NOW_ETH_ALEN);
    memcpy(s_key, key, ESPNOW_KEY_LEN);
    s_has_peer = true;
    s_status.paired = true;
    memcpy(s_status.peer_mac, peer, ESP_NOW_ETH_ALEN);
    mac_to_str(peer, s_status.peer_str);
    esp_now_set_pmk(s_key);
    add_peer(s_peer_mac, s_key, true);
    ESP_LOGI(TAG, "Restored ESP-NOW peer %s", s_status.peer_str);
  } else {
    ESP_LOGW(TAG, "No ESP-NOW peer configured yet");
  }

  s_active = true;
  s_status.active = true;
  if (xTaskCreate(espnow_task, "espnow", 6144, NULL, 4, &s_task) != pdPASS) {
    ESP_LOGE(TAG, "Failed to start ESP-NOW task");
  }

  if (start_pairing || !s_has_peer) {
    espnow_link_start_pairing();
  }

  char own_str[18];
  mac_to_str(s_own_mac, own_str);
  ESP_LOGI(TAG, "ESP-NOW LR %s, MAC %s, channel %u", espnow_role_name(role),
           own_str, s_channel);
  return ESP_OK;
}

void espnow_link_set_role(espnow_role_t role) {
  if (!s_lock || (role != ESPNOW_ROLE_METER &&
                  role != ESPNOW_ROLE_INVERTER)) {
    return;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_role = role;
  s_status.role = role;
  xSemaphoreGive(s_lock);
}

bool espnow_link_is_active(void) { return s_active; }

bool espnow_link_is_pairing(void) {
  if (!s_lock) {
    return false;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  bool pairing = s_pairing;
  xSemaphoreGive(s_lock);
  return pairing;
}

bool espnow_link_has_peer(void) {
  if (!s_lock) {
    return false;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  bool paired = s_has_peer;
  xSemaphoreGive(s_lock);
  return paired;
}

espnow_status_t espnow_link_get_status(void) {
  espnow_status_t out = {0};
  if (!s_lock) {
    return out;
  }

  xSemaphoreTake(s_lock, portMAX_DELAY);
  out = s_status;
  out.active = s_active;
  out.paired = s_has_peer;
  out.pairing = s_pairing;
  out.role = s_role;
  out.channel = s_channel;
  memcpy(out.peer_mac, s_peer_mac, ESP_NOW_ETH_ALEN);
  mac_to_str(s_peer_mac, out.peer_str);
  xSemaphoreGive(s_lock);
  return out;
}

esp_err_t espnow_link_send_p1(const p1_reading_t *reading) {
  if (!reading) {
    return ESP_ERR_INVALID_ARG;
  }
  if (!s_lock) {
    return ESP_ERR_INVALID_STATE;
  }

  bool ready = false;
  uint8_t peer[ESP_NOW_ETH_ALEN];
  uint16_t seq = 0;

  xSemaphoreTake(s_lock, portMAX_DELAY);
  ready = s_active && s_has_peer && !s_pairing;
  memcpy(peer, s_peer_mac, ESP_NOW_ETH_ALEN);
  seq = ++s_seq;
  xSemaphoreGive(s_lock);

  if (!ready) {
    return ESP_ERR_INVALID_STATE;
  }

  espnow_packet_t pkt;
  espnow_packet_init_p1(&pkt, s_role, seq, reading,
                        (uint32_t)(esp_timer_get_time() / 1000));
  return esp_now_send(peer, (const uint8_t *)&pkt, sizeof(pkt));
}

void espnow_link_set_p1_sink(p1_sink_fn sink) {
  if (!s_lock) {
    return;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_p1_sink = sink;
  xSemaphoreGive(s_lock);
}
