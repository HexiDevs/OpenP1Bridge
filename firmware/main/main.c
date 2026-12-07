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
#include "mqtt.h"
#include "p1.h"
#include "pin_lock.h"
#include "power_input.h"
#include "rs485.h"
#include "settings.h"
#include "status.h"
#include "storage.h"
#include "websocket.h"
#include "wifi.h"

#include "esp_log.h"

static const char *TAG = APP_LOG_TAG;

// Start the normal Wi-Fi services (web UI, mDNS, status/log pushes).
static void start_web_stack(void) {
  mdns_service_start();
  power_input_start();
  led_status_start();
  rs485_start();
  websocket_init();
  http_server_start();
  status_push_start();
  p1_push_start();
  mqtt_start();
  log_push_start();
}

void app_main(void) {
  // Capture logs into RAM first, so the web UI can show the boot sequence.
  log_buffer_init();

  ESP_LOGI(APP_LOG_TAG, "OpenP1Bridge firmware started (%s)", APP_VERSION);

  // Order matters: settings are loaded before anything reads them.
  storage_init();
  nvs_init();
  settings_init();
  pin_lock_init();
  led_init();
  boot_button_init();

  bool pair_request = boot_button_take_pair_request();

  // Single runtime mode: Wi-Fi, web UI and ESP-NOW always share the radio.
  // ESP-NOW is active automatically when a peer is stored; pairing is only
  // started on BOOT long-press or from the web UI.
  app_mode_set(APP_MODE_BRIDGE);
  ESP_LOGI(TAG, "Starting bridge (Wi-Fi + web + ESP-NOW)");

  wifi_init();

  if (!wifi_wait_for_connected(15000)) {
    ESP_LOGW(TAG,
             "Wi-Fi is not connected yet; continuing with the setup AP and "
             "the current ESP-NOW channel");
  }

  bool espnow_ready = false;
  if (espnow_link_attach(ESPNOW_ROLE_INVERTER, pair_request, false) == ESP_OK) {
    espnow_ready = true;
    espnow_forward_start();
  } else {
    ESP_LOGE(TAG, "ESP-NOW attach failed; continuing with Wi-Fi/web only");
  }

  p1_init_source("auto");
  start_web_stack();

  if (!espnow_ready) {
    led_status_set_color("espnow.error", LED_PRIO_CRITICAL, 255, 0, 0,
                         LED_PATTERN_BLINK, 500);
  }
}
