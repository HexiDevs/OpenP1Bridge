#include "commands.h"

#include "app_config.h"
#include "led.h"
#include "wifi.h"

#include "esp_timer.h"

// `get_status` — version, uptime, Wi-Fi and LED state.

void cmd_get_status(command_ctx_t *ctx) {
  (void)ctx->params;

  cJSON *result = cJSON_CreateObject();
  cJSON_AddStringToObject(result, "version", APP_VERSION);
  cJSON_AddNumberToObject(result, "uptime_ms",
                          (double)(esp_timer_get_time() / 1000));

  wifi_status_t wifi = wifi_get_status();
  cJSON *wifi_obj = cJSON_AddObjectToObject(result, "wifi");
  cJSON_AddBoolToObject(wifi_obj, "connected", wifi.connected);
  cJSON_AddBoolToObject(wifi_obj, "ap_mode", wifi.ap_mode);
  cJSON_AddStringToObject(wifi_obj, "ssid", wifi.ssid);
  cJSON_AddStringToObject(wifi_obj, "ip", wifi.ip);
  cJSON_AddNumberToObject(wifi_obj, "rssi", wifi.rssi);

  cJSON *led_obj = cJSON_AddObjectToObject(result, "led");
  cJSON_AddNumberToObject(led_obj, "brightness", led_get_brightness());

  cmd_result(ctx, result);
}
