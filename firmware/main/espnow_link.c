#include "espnow_link.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "led.h"
#include "settings.h"
#include "wifi.h"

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
// When the detached node pairs with a Wi-Fi-connected peer it does not know
// the peer's channel. Hop through the 2.4 GHz channels and lock as soon as a
// valid pairing frame arrives.
#define ESPNOW_SCAN_DWELL_MS 700

static const char *TAG = APP_LOG_TAG;

static const uint8_t k_broadcast[ESP_NOW_ETH_ALEN] = {0xFF, 0xFF, 0xFF,
                                                      0xFF, 0xFF, 0xFF};

static bool s_active = false;
static bool s_pairing = false;
static bool s_has_peer = false;
static bool s_broadcast_added = false;
static bool s_has_p1 = false;
static bool s_attached = false;
static bool s_lr = false;
static bool s_scan_channels = false;
static espnow_role_t s_role = ESPNOW_ROLE_NONE;
static wifi_interface_t s_ifidx = WIFI_IF_STA;
static uint8_t s_own_mac[ESP_NOW_ETH_ALEN];
static uint8_t s_peer_mac[ESP_NOW_ETH_ALEN];
static uint8_t s_key[ESPNOW_KEY_LEN];
static uint8_t s_channel = 1;
static uint8_t s_restore_channel = 1;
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
static int64_t s_last_scan_ms = 0;
// Keep the broadcast peer alive briefly after a successful pair so the confirm
// frame can still be transmitted. Removing it immediately can drop the frame
// and leave the other node stuck in pairing.
static int64_t s_broadcast_remove_at_ms = 0;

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

// Configure the per-peer rate for long-range mode. Standard ESP-NOW keeps the
// driver default (1 Mbps).
static void apply_peer_rate(const uint8_t mac[ESP_NOW_ETH_ALEN]) {
  if (!s_lr) {
    return;
  }
  esp_now_rate_config_t config = {
      .phymode = WIFI_PHY_MODE_LR,
      .rate = WIFI_PHY_RATE_LORA_500K,
  };
  esp_err_t err = esp_now_set_peer_rate_config(mac, &config);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Could not set ESP-NOW LR rate: %s", esp_err_to_name(err));
  }
}

// `channel` is 0 for "follow the current channel" (used when attached to a
// Wi-Fi AP and while channel scanning), or an explicit channel for detached
// operation.
static esp_err_t add_peer(const uint8_t mac[ESP_NOW_ETH_ALEN],
                          const uint8_t *lmk, bool encrypt, uint8_t channel) {
  esp_now_peer_info_t peer = {0};
  memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
  peer.channel = channel;
  peer.ifidx = s_ifidx;
  peer.encrypt = encrypt;
  if (encrypt && lmk) {
    memcpy(peer.lmk, lmk, ESPNOW_KEY_LEN);
  }

  esp_err_t err = esp_now_add_peer(&peer);
  if (err == ESP_ERR_ESPNOW_EXIST) {
    esp_now_del_peer(mac);
    err = esp_now_add_peer(&peer);
  }
  if (err == ESP_OK && encrypt) {
    apply_peer_rate(mac);
  }
  return err;
}

static void add_broadcast_peer(void) {
  if (s_broadcast_added) {
    return;
  }
  uint8_t channel = (s_attached || s_scan_channels) ? 0 : s_channel;
  if (add_peer(k_broadcast, NULL, false, channel) == ESP_OK) {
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
  s_scan_channels = false;
  s_pending_valid = false;
  s_status.paired = true;
  s_status.pairing = false;
  s_status.channel = s_channel;
  memcpy(s_status.peer_mac, peer, ESP_NOW_ETH_ALEN);
  snprintf(s_status.peer_str, sizeof(s_status.peer_str), "%s", peer_str);
  // Delay peer-list cleanup until the confirm send has had time to leave the
  // radio. Removing it here can drop the confirm and leave the peer pairing.
  s_broadcast_remove_at_ms = esp_timer_get_time() / 1000 + 500;
  xSemaphoreGive(s_lock);

  led_status_clear("espnow.pairing");
  esp_now_set_pmk(s_key);
  add_peer(s_peer_mac, s_key, true, s_attached ? 0 : s_channel);

  // Persist the pairing (and the channel it was found on) so it survives a
  // reboot. The channel is especially important for the detached node, which
  // discovered the Wi-Fi node's channel while pairing.
  cJSON *patch = cJSON_CreateObject();
  if (patch) {
    cJSON_AddStringToObject(patch, "espnowPeer", peer_str);
    cJSON_AddStringToObject(patch, "espnowKey", key_hex);
    cJSON_AddNumberToObject(patch, "espnowChannel", s_channel);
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
  uint8_t current_channel = 0;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  already = s_pairing;
  if (!already) {
    s_pairing = true;
    s_pending_valid = false;
    s_status.pairing = true;
    s_pair_deadline_ms = esp_timer_get_time() / 1000 +
                         (int64_t)CONFIG_ESPNOW_PAIR_TIMEOUT_SEC * 1000;
    s_last_announce_ms = 0;
    s_last_scan_ms = 0;
    s_broadcast_remove_at_ms = 0;
    if (s_attached) {
      // The station channel may have changed since boot (AP roaming).
      wifi_status_t wifi = wifi_get_status();
      current_channel = wifi_get_channel();
      if (current_channel >= 1 && current_channel <= 13) {
        s_channel = current_channel;
        s_status.channel = current_channel;
      }
      // A connected station is pinned to the AP channel. An AP-only node (or a
      // station that has not connected yet) can hop to find the peer.
      s_scan_channels = !(wifi.connected && !wifi.ap_mode);
      s_restore_channel = s_channel;
    } else {
      // Detached operation does not know the peer's channel: scan.
      s_scan_channels = true;
      s_restore_channel = s_channel;
    }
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
  bool restore_channel = false;
  bool has_peer = false;
  uint8_t peer[ESP_NOW_ETH_ALEN];
  uint8_t key[ESPNOW_KEY_LEN];
  uint8_t channel = 1;

  xSemaphoreTake(s_lock, portMAX_DELAY);
  was_pairing = s_pairing;
  if (was_pairing && s_scan_channels) {
    // Pairing timed out while hopping channels. Return to the stored channel
    // so an existing pair keeps working.
    s_scan_channels = false;
    channel = s_restore_channel ? s_restore_channel : 1;
    s_channel = channel;
    s_status.channel = channel;
    restore_channel = true;
  }
  has_peer = s_has_peer;
  memcpy(peer, s_peer_mac, ESP_NOW_ETH_ALEN);
  memcpy(key, s_key, ESPNOW_KEY_LEN);
  s_pairing = false;
  s_pending_valid = false;
  s_status.pairing = false;
  xSemaphoreGive(s_lock);

  if (restore_channel) {
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (has_peer) {
      add_peer(peer, key, true, channel);
    }
  }

  if (was_pairing) {
    remove_broadcast_peer();
    led_status_clear("espnow.pairing");
    ESP_LOGI(TAG, "Pairing window closed");
  }
}

esp_err_t espnow_link_clear_pairing(void) {
  if (!s_lock) {
    return ESP_ERR_INVALID_STATE;
  }

  bool has_peer = false;
  uint8_t peer[ESP_NOW_ETH_ALEN];

  xSemaphoreTake(s_lock, portMAX_DELAY);
  has_peer = s_has_peer;
  memcpy(peer, s_peer_mac, ESP_NOW_ETH_ALEN);
  s_has_peer = false;
  s_pairing = false;
  s_scan_channels = false;
  s_pending_valid = false;
  s_status.paired = false;
  s_status.pairing = false;
  s_status.role = ESPNOW_ROLE_NONE;
  s_status.rssi = 0;
  memset(s_status.peer_mac, 0, ESP_NOW_ETH_ALEN);
  s_status.peer_str[0] = '\0';
  memset(s_peer_mac, 0, ESP_NOW_ETH_ALEN);
  memset(s_key, 0, ESPNOW_KEY_LEN);
  xSemaphoreGive(s_lock);

  if (has_peer) {
    esp_now_del_peer(peer);
  }
  remove_broadcast_peer();
  led_status_clear("espnow.pairing");
  led_status_clear("espnow.paired");

  // Clear the pairing from NVS so it stays removed after a reboot.
  cJSON *patch = cJSON_CreateObject();
  if (!patch) {
    return ESP_ERR_NO_MEM;
  }
  cJSON_AddStringToObject(patch, "espnowPeer", "");
  cJSON_AddStringToObject(patch, "espnowKey", "");
  settings_set_pending(patch);
  bool saved = settings_commit_and_save();
  cJSON_Delete(patch);

  ESP_LOGI(TAG, "ESP-NOW pairing cleared");
  return saved ? ESP_OK : ESP_FAIL;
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
  bool lock_channel = false;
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

  // A valid pairing frame can only arrive on the peer's channel. Stop hopping
  // immediately so the response/confirm handshake stays on this channel.
  if (pairing && s_scan_channels &&
      (pkt.type == ESPNOW_PKT_PAIR_ANNOUNCE ||
       pkt.type == ESPNOW_PKT_PAIR_RESPONSE ||
       pkt.type == ESPNOW_PKT_PAIR_CONFIRM)) {
    s_scan_channels = false;
    lock_channel = true;
  }
  xSemaphoreGive(s_lock);

  if (lock_channel) {
    ESP_LOGI(TAG, "Pairing frame on channel %u, staying on this channel",
             s_channel);
  }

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
      // Send the confirm twice so a single lost frame does not leave the key
      // generator stuck in the pairing animation.
      esp_now_send(k_broadcast, (const uint8_t *)&confirm, sizeof(confirm));
      vTaskDelay(pdMS_TO_TICKS(50));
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
    bool scan = false;
    int64_t deadline = 0;
    int64_t last_announce = 0;
    int64_t last_scan = 0;
    int64_t broadcast_remove_at = 0;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    pairing = s_pairing;
    scan = s_scan_channels;
    deadline = s_pair_deadline_ms;
    last_announce = s_last_announce_ms;
    last_scan = s_last_scan_ms;
    broadcast_remove_at = s_broadcast_remove_at_ms;
    xSemaphoreGive(s_lock);

    if (pairing) {
      if (deadline > 0 && now >= deadline) {
        espnow_link_stop_pairing();
        vTaskDelay(pdMS_TO_TICKS(ESPNOW_TASK_MS));
        continue;
      }

      bool send_now = last_announce == 0 ||
                      (now - last_announce) >= ESPNOW_ANNOUNCE_MS;

      // While the detached node does not know the peer's channel, hop through
      // the 2.4 GHz band. A valid pairing frame stops the scan in recv_cb().
      if (scan && (last_scan == 0 ||
                   (now - last_scan) >= ESPNOW_SCAN_DWELL_MS)) {
        bool should_switch = false;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        should_switch = s_scan_channels;
        xSemaphoreGive(s_lock);

        if (should_switch) {
          uint8_t next = (uint8_t)(esp_random() % 13) + 1;
          if (next == s_channel) {
            next = (uint8_t)((next % 13) + 1);
          }
          esp_err_t err =
              esp_wifi_set_channel(next, WIFI_SECOND_CHAN_NONE);
          if (err == ESP_OK) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            if (s_scan_channels) {
              s_channel = next;
              s_status.channel = next;
              s_last_scan_ms = now;
            }
            xSemaphoreGive(s_lock);
            send_now = true;
          } else {
            ESP_LOGW(TAG, "Could not switch to channel %u: %s", next,
                     esp_err_to_name(err));
          }
        }
      }

      if (send_now) {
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

    // Pairing finished; release the broadcast peer after a short grace period
    // so the final confirm frame can be sent.
    if (!pairing && broadcast_remove_at > 0 && now >= broadcast_remove_at) {
      remove_broadcast_peer();
      xSemaphoreTake(s_lock, portMAX_DELAY);
      s_broadcast_remove_at_ms = 0;
      xSemaphoreGive(s_lock);
    }

    vTaskDelay(pdMS_TO_TICKS(ESPNOW_TASK_MS));
  }
}

static esp_err_t common_setup(espnow_role_t role, bool has_p1) {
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
  return ESP_OK;
}

static bool parse_stored_peer(uint8_t peer[ESP_NOW_ETH_ALEN],
                              uint8_t key[ESPNOW_KEY_LEN]) {
  const char *peer_text = settings_get_string("espnowPeer", "");
  const char *key_text = settings_get_string("espnowKey", "");
  return str_to_mac(peer_text, peer) &&
         hex_to_bytes(key_text, key, ESPNOW_KEY_LEN);
}

static void install_stored_peer(const uint8_t peer[ESP_NOW_ETH_ALEN],
                                const uint8_t key[ESPNOW_KEY_LEN],
                                uint8_t channel) {
  memcpy(s_peer_mac, peer, ESP_NOW_ETH_ALEN);
  memcpy(s_key, key, ESPNOW_KEY_LEN);
  s_has_peer = true;
  s_status.paired = true;
  memcpy(s_status.peer_mac, peer, ESP_NOW_ETH_ALEN);
  mac_to_str(peer, s_status.peer_str);
  esp_now_set_pmk(s_key);
  add_peer(s_peer_mac, s_key, true, channel);
  ESP_LOGI(TAG, "Restored ESP-NOW peer %s", s_status.peer_str);
}

static void start_task_and_pairing(bool start_pairing) {
  s_active = true;
  s_status.active = true;
  if (xTaskCreate(espnow_task, "espnow", 6144, NULL, 4, &s_task) != pdPASS) {
    ESP_LOGE(TAG, "Failed to start ESP-NOW task");
  }

  // Pairing is explicit: never open a pairing window just because no peer is
  // stored. ESP-NOW stays idle until BOOT long-press or the web UI asks.
  if (start_pairing) {
    espnow_link_start_pairing();
  }
}

esp_err_t espnow_link_attach(espnow_role_t role, bool start_pairing,
                             bool has_p1) {
  if (s_active) {
    return ESP_OK;
  }

  wifi_mode_t mode = WIFI_MODE_NULL;
  if (esp_wifi_get_mode(&mode) != ESP_OK || mode == WIFI_MODE_NULL) {
    ESP_LOGE(TAG, "Wi-Fi is not initialized; cannot attach ESP-NOW");
    return ESP_ERR_INVALID_STATE;
  }

  esp_err_t err = common_setup(role, has_p1);
  if (err != ESP_OK) {
    return err;
  }

  s_attached = true;
  s_lr = settings_get_bool("espnowLr", false);
  s_ifidx = wifi_has_sta_interface() ? WIFI_IF_STA : WIFI_IF_AP;
  s_channel = wifi_get_channel();
  if (s_channel < 1 || s_channel > 13) {
    s_channel = 1;
  }
  s_status.channel = s_channel;
  s_scan_channels = false;

  // wifi_init() already applied the ESP-NOW protocol (standard or LR) before
  // associating, so do not reconfigure it while the station is connected.
  esp_wifi_set_max_tx_power((int8_t)CONFIG_ESPNOW_TX_POWER);
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_get_mac(s_ifidx, s_own_mac);

  err = esp_now_init();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_now_init failed: %s", esp_err_to_name(err));
    return err;
  }
  esp_now_register_recv_cb(recv_cb);
  esp_now_register_send_cb(send_cb);

  uint8_t stored_peer[ESP_NOW_ETH_ALEN];
  uint8_t stored_key[ESPNOW_KEY_LEN];
  if (parse_stored_peer(stored_peer, stored_key)) {
    install_stored_peer(stored_peer, stored_key, 0);
  } else {
    ESP_LOGW(TAG, "No ESP-NOW peer configured yet");
  }

  start_task_and_pairing(start_pairing);

  char own_str[18];
  mac_to_str(s_own_mac, own_str);
  ESP_LOGI(TAG, "ESP-NOW %s attached to Wi-Fi %s, MAC %s, channel %u",
           s_lr ? "LR" : "standard", espnow_role_name(role), own_str,
           s_channel);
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
  bool attached = s_attached;
  memcpy(out.peer_mac, s_peer_mac, ESP_NOW_ETH_ALEN);
  mac_to_str(s_peer_mac, out.peer_str);
  xSemaphoreGive(s_lock);

  // The station may have roamed to another AP channel since pairing.
  if (attached) {
    uint8_t current = wifi_get_channel();
    if (current >= 1 && current <= 13) {
      out.channel = current;
    }
  }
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
