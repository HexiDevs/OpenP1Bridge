#include "wifi.h"

#include "app_config.h"
#include "captive_portal.h"
#include "settings.h"

#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Start a fallback access point after this many failed station attempts.
#define WIFI_MAX_STA_ATTEMPTS 5

static const char *TAG = APP_LOG_TAG;

static wifi_status_t s_status = {
    .connected = false,
    .ap_mode = false,
    .ssid = "",
    .ip = "0.0.0.0",
    .rssi = 0,
};

static int s_sta_attempts = 0;
static esp_netif_t *s_sta_netif = NULL;
static bool s_espnow_lr = false;

// A network is "unset" when it is empty or still the Kconfig placeholder.
static bool ssid_is_unset(const char *ssid) {
  return !ssid || ssid[0] == '\0' || strcmp(ssid, "your_ssid") == 0;
}

// Apply the station protocol. Standard ESP-NOW uses normal 802.11b/g/n; long
// range additionally enables the LR protocol. The AP interface intentionally
// stays on b/g/n so normal phones/laptops can still join the fallback AP.
static void apply_sta_protocol(void) {
  uint8_t protocol = WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N;
  if (s_espnow_lr) {
    protocol |= WIFI_PROTOCOL_LR;
  }
  esp_err_t err = esp_wifi_set_protocol(WIFI_IF_STA, protocol);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Could not set Wi-Fi protocol: %s", esp_err_to_name(err));
  }
}

// Configure and enable the soft access point. Safe to call while WiFi is
// running (used both at boot and as a runtime fallback). The AP name/password
// are independent of the station credentials (`apSsid`/`apPassword`).
static void configure_ap(void) {
  const char *name = settings_get_string("apSsid", "");
  const char *pass = settings_get_string("apPassword", "");
  const char *ap_ssid = (name && name[0]) ? name : APP_NAME;

  wifi_config_t ap_config = {0};
  snprintf((char *)ap_config.ap.ssid, sizeof(ap_config.ap.ssid), "%s", ap_ssid);
  ap_config.ap.ssid_len = strlen(ap_ssid);
  ap_config.ap.channel = 1;
  ap_config.ap.max_connection = 4;

  if (pass && strlen(pass) >= 8) {
    snprintf((char *)ap_config.ap.password, sizeof(ap_config.ap.password), "%s",
             pass);
    ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
  } else {
    ap_config.ap.authmode = WIFI_AUTH_OPEN;
  }

  // The station interface stays alive so ESP-NOW keeps working while the
  // setup/fallback AP is active.
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  esp_wifi_set_config(WIFI_IF_AP, &ap_config);

  strncpy(s_status.ssid, ap_ssid, sizeof(s_status.ssid) - 1);
  s_status.ssid[sizeof(s_status.ssid) - 1] = '\0';
  snprintf(s_status.ip, sizeof(s_status.ip), "192.168.4.1");
  s_status.connected = true;
  s_status.ap_mode = true;
  s_status.rssi = 0;

  ESP_LOGI(TAG, "Access point active: SSID '%s'", ap_ssid);

  // A client that joins the AP has no Internet, so hijack DNS and redirect its
  // connectivity probes to the web UI (captive portal).
  captive_portal_start();
}

static void fallback_ap_timer_cb(void *arg) {
  (void)arg;
  configure_ap();
}

// Defer the mode switch out of the WiFi event handler.
static void schedule_fallback_ap(void) {
  const esp_timer_create_args_t args = {
      .callback = fallback_ap_timer_cb,
      .name = "ap_fallback",
  };
  esp_timer_handle_t timer = NULL;
  if (esp_timer_create(&args, &timer) == ESP_OK) {
    esp_timer_start_once(timer, 50 * 1000);
  } else {
    fallback_ap_timer_cb(NULL);
  }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    s_status.connected = false;
    s_status.rssi = 0;

    if (s_status.ap_mode) {
      return;
    }

    wifi_event_sta_disconnected_t *event =
        (wifi_event_sta_disconnected_t *)event_data;
    s_sta_attempts++;
    ESP_LOGW(TAG, "Wi-Fi disconnected (reason=%d), attempt %d/%d", event->reason,
             s_sta_attempts, WIFI_MAX_STA_ATTEMPTS);

    if (s_sta_attempts >= WIFI_MAX_STA_ATTEMPTS) {
      ESP_LOGW(TAG, "Could not connect after %d attempts, starting fallback AP",
               s_sta_attempts);
      schedule_fallback_ap();
      return;
    }

    esp_wifi_connect();
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    snprintf(s_status.ip, sizeof(s_status.ip), IPSTR, IP2STR(&event->ip_info.ip));

    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      s_status.rssi = ap.rssi;
    }
    s_status.connected = true;
    s_sta_attempts = 0;
    ESP_LOGI(TAG, "Wi-Fi connected, IP: " IPSTR, IP2STR(&event->ip_info.ip));
  }
}

// Apply a static IPv4 address (with a /24 netmask and .1 gateway). DHCP is
// stopped so the address is not overwritten.
static void apply_static_ip(esp_netif_t *netif, const char *address) {
  esp_netif_ip_info_t ip = {0};
  if (esp_netif_str_to_ip4(address, &ip.ip) != ESP_OK) {
    ESP_LOGW(TAG, "Invalid static IP '%s', falling back to DHCP", address);
    return;
  }

  ip.netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);
  ip.gw.addr = (ip.ip.addr & ip.netmask.addr) | ESP_IP4TOADDR(0, 0, 0, 1);

  esp_err_t err = esp_netif_dhcpc_stop(netif);
  if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
    ESP_LOGW(TAG, "dhcpc_stop failed: %s", esp_err_to_name(err));
  }
  err = esp_netif_set_ip_info(netif, &ip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to set static IP: %s", esp_err_to_name(err));
    return;
  }

  esp_netif_dns_info_t dns = {0};
  dns.ip.type = ESP_IPADDR_TYPE_V4;
  dns.ip.u_addr.ip4.addr = ip.gw.addr;
  esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);

  ESP_LOGI(TAG, "Using static IP %s", address);
}

bool wifi_is_configured(void) {
  if (settings_get_bool("apMode", false)) {
    return true;
  }
  return !ssid_is_unset(settings_get_string("wifiSsid", ""));
}

bool wifi_has_sta_interface(void) { return s_sta_netif != NULL; }

void wifi_init(void) {
  esp_netif_init();
  esp_event_loop_create_default();

  const char *hostname = settings_get_string("hostname", APP_HOSTNAME_DEFAULT);
  const bool ap_setting = settings_get_bool("apMode", false);
  const char *ssid = settings_get_string("wifiSsid", "");
  const char *pass = settings_get_string("wifiPassword", "");
  const bool setup_ap = ap_setting || ssid_is_unset(ssid);
  s_espnow_lr = settings_get_bool("espnowLr", false);

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_wifi_init(&cfg);

  // The AP interface is created up front so a runtime fallback can enable it.
  esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
  esp_netif_set_hostname(ap_netif, hostname);

  // The station interface is always created: ESP-NOW uses it, also while the
  // device runs as an access point.
  s_sta_netif = esp_netif_create_default_wifi_sta();
  esp_netif_set_hostname(s_sta_netif, hostname);

  if (setup_ap) {
    if (!ap_setting) {
      ESP_LOGW(TAG, "No Wi-Fi network configured, starting setup access point");
    }
    configure_ap();
    esp_wifi_start();
    apply_sta_protocol();
    return;
  }

  if (strcmp(settings_get_string("ipMode", "dhcp"), "static") == 0) {
    apply_static_ip(s_sta_netif, settings_get_string("ipAddress", ""));
  }

  esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                      &wifi_event_handler, NULL, NULL);
  esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                      &wifi_event_handler, NULL, NULL);

  wifi_config_t wifi_config = {0};
  snprintf((char *)wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid), "%s",
           ssid);
  snprintf((char *)wifi_config.sta.password, sizeof(wifi_config.sta.password),
           "%s", pass);
  wifi_config.sta.threshold.authmode =
      (strlen(pass) > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

  strncpy(s_status.ssid, ssid, sizeof(s_status.ssid) - 1);

  esp_wifi_set_mode(WIFI_MODE_STA);
  esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
  esp_wifi_start();
  apply_sta_protocol();

  ESP_LOGI(TAG, "Connecting to Wi-Fi SSID: %s", ssid);
  esp_wifi_connect();
}

bool wifi_wait_for_connected(uint32_t timeout_ms) {
  if (s_status.ap_mode) {
    return true;
  }

  int64_t deadline_ms = esp_timer_get_time() / 1000 + (int64_t)timeout_ms;
  while (!s_status.connected) {
    if (esp_timer_get_time() / 1000 >= deadline_ms) {
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  return true;
}

uint8_t wifi_get_channel(void) {
  uint8_t primary = 0;
  wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
  if (esp_wifi_get_channel(&primary, &second) != ESP_OK) {
    return 0;
  }
  return primary;
}

wifi_status_t wifi_get_status(void) { return s_status; }

void wifi_refresh_rssi(void) {
  if (!s_status.connected || s_status.ap_mode) {
    return;
  }

  wifi_ap_record_t ap;
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
    s_status.rssi = ap.rssi;
  }
}

int wifi_scan(wifi_ap_t *out, int max) {
  if (!out || max <= 0) {
    return 0;
  }

  // Scanning requires the station interface; temporarily enable it in AP mode.
  wifi_mode_t original_mode;
  bool restore_ap = false;
  if (esp_wifi_get_mode(&original_mode) == ESP_OK &&
      original_mode == WIFI_MODE_AP) {
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    restore_ap = true;
  }

  int found = 0;
  wifi_scan_config_t scan_config = {.show_hidden = false};
  esp_err_t err = esp_wifi_scan_start(&scan_config, true);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Wi-Fi scan failed: %s", esp_err_to_name(err));
  } else {
    uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);
    if (count > max) {
      count = max;
    }
    if (count > 0) {
      wifi_ap_record_t *records = calloc(count, sizeof(*records));
      if (records) {
        esp_wifi_scan_get_ap_records(&count, records);
        for (uint16_t i = 0; i < count; i++) {
          snprintf(out[i].ssid, sizeof(out[i].ssid), "%s", records[i].ssid);
          out[i].rssi = records[i].rssi;
          out[i].secure = records[i].authmode != WIFI_AUTH_OPEN;
        }
        found = count;
        free(records);
      }
    }
    esp_wifi_clear_ap_list();
  }

  if (restore_ap) {
    esp_wifi_set_mode(WIFI_MODE_AP);
  }
  return found;
}
