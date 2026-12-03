#include "wifi.h"

#include "app_config.h"
#include "settings.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"

static const char *TAG = APP_LOG_TAG;

static wifi_status_t s_status = {
    .connected = false,
    .ssid = "",
    .ip = "0.0.0.0",
    .rssi = 0,
};

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    wifi_event_sta_disconnected_t *event =
        (wifi_event_sta_disconnected_t *)event_data;
    s_status.connected = false;
    s_status.rssi = 0;
    ESP_LOGW(TAG, "Wi-Fi disconnected (reason=%d), retrying...", event->reason);
    esp_wifi_connect();
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    snprintf(s_status.ip, sizeof(s_status.ip), IPSTR, IP2STR(&event->ip_info.ip));

    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      s_status.rssi = ap.rssi;
    }
    s_status.connected = true;
    ESP_LOGI(TAG, "Wi-Fi connected, IP: " IPSTR, IP2STR(&event->ip_info.ip));
  }
}

void wifi_init(void) {
  esp_netif_init();
  esp_event_loop_create_default();
  esp_netif_t *sta_netif = esp_netif_create_default_wifi_sta();
  esp_netif_set_hostname(sta_netif,
                         settings_get_string("hostname", APP_HOSTNAME_DEFAULT));

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_wifi_init(&cfg);

  esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                      &wifi_event_handler, NULL, NULL);
  esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                      &wifi_event_handler, NULL, NULL);

  const char *ssid = settings_get_string("wifiSsid", "");
  const char *pass = settings_get_string("wifiPassword", "");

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

  ESP_LOGI(TAG, "Connecting to Wi-Fi SSID: %s", ssid);
  esp_wifi_connect();
}

wifi_status_t wifi_get_status(void) { return s_status; }
