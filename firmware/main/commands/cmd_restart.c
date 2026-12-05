#include "commands.h"

#include "jsonrpc.h"
#include "led.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"

#define RESTART_DELAY_US (500 * 1000)

static void restart_timer_cb(void *arg) {
  (void)arg;
  esp_restart();
}

// `restart` — commit pending settings to NVS, acknowledge, then reboot.
// On a failed save the request fails and the device stays up.

void cmd_restart(command_ctx_t *ctx) {
  (void)ctx->params;

  if (!settings_commit_and_save()) {
    cmd_error(ctx, JSONRPC_INTERNAL_ERROR, "failed to save settings");
    return;
  }

  // White while the device is about to reboot.
  led_status_set_color("restart", LED_PRIO_CRITICAL, 255, 255, 255,
                       LED_PATTERN_SOLID, 0);

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "restarting", true);
  cmd_result(ctx, result);

  // Delay briefly so the response can be flushed to the client first.
  const esp_timer_create_args_t args = {
      .callback = restart_timer_cb,
      .name = "restart",
  };
  esp_timer_handle_t timer = NULL;
  if (esp_timer_create(&args, &timer) == ESP_OK) {
    esp_timer_start_once(timer, RESTART_DELAY_US);
  } else {
    esp_restart();
  }
}
