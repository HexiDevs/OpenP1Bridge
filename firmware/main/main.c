#include "app_config.h"
#include "app_mode.h"
#include "boot_button.h"
#include "espnow_forward.h"
#include "espnow_link.h"
#include "http_server.h"
#include "led.h"
#include "led_status.h"
#include "log_buffer.h"
#include "mdns_service.h"
#include "p1.h"
#include "power_input.h"
#include "rs485.h"
#include "settings.h"
#include "status.h"
#include "storage.h"
#include "websocket.h"
#include "wifi.h"

#include "esp_log.h"

static const char *TAG = APP_LOG_TAG;

void app_main(void) {
  // Capture logs into RAM first, so the web UI can show the boot sequence.
  log_buffer_init();

  ESP_LOGI(APP_LOG_TAG, "OpenP1Bridge firmware started (%s)", APP_VERSION);

  // Order matters: settings are loaded before anything reads them.
  storage_init();
  nvs_init();
  settings_init();
  led_init();
  boot_button_init();

  bool pair_request = boot_button_take_pair_request();

  if (boot_button_config_mode()) {
    // Wi-Fi mode: respect the saved AP/STA settings (SSID, apMode, IP, ...).
    app_mode_set(APP_MODE_STANDALONE);
    wifi_init();
    mdns_service_start();
    power_input_start();
    p1_init();
    led_status_start();
    rs485_start();
    websocket_init();
    http_server_start();
    status_push_start();
    p1_push_start();
    log_push_start();
    return;
  }

  // Detached ESP-NOW mode: no Wi-Fi, no HTTP server.
  app_mode_set(APP_MODE_ESPNOW);
  ESP_LOGI(TAG, "Starting ESP-NOW LR auto link");

  // Pair immediately; there is no sensor/role detection delay. After pairing,
  // the "auto" P1 source runs both the local DSMR input and the ESP-NOW
  // receiver and switches the operational role dynamically based on fresh
  // local P1 data.
  if (espnow_link_init(ESPNOW_ROLE_INVERTER, pair_request, false) == ESP_OK) {
    p1_init_source("auto");
    espnow_forward_start();
    led_status_start();
    return;
  }

  ESP_LOGE(TAG, "ESP-NOW init failed; short-press BOOT for Wi-Fi mode");
  led_status_set_color("espnow.error", LED_PRIO_CRITICAL, 255, 0, 0,
                       LED_PATTERN_BLINK, 500);
}
