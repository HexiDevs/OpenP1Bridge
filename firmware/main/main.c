#include "app_config.h"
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

void app_main(void) {
  // Capture logs into RAM first, so the web UI can show the boot sequence.
  log_buffer_init();

  ESP_LOGI(APP_LOG_TAG, "OpenP1Bridge firmware started (%s)", APP_VERSION);

  // Order matters: settings are loaded before anything reads them, and the
  // broadcast queue exists before the HTTP server accepts connections.
  storage_init();
  nvs_init();
  settings_init();
  wifi_init();
  mdns_service_start();
  led_init();
  power_input_start();
  p1_init();
  // Translate Wi-Fi/P1 state into LED statuses. OTA and restart set their own
  // higher-priority statuses on top of this.
  led_status_start();
  rs485_start();
  websocket_init();
  http_server_start();
  // Needs the WebSocket server to be up: it pushes status to connected clients.
  status_push_start();
  p1_push_start();
  log_push_start();
}
