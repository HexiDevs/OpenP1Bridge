#include "commands.h"

#include "jsonrpc.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"

#define RESET_DELAY_US (500 * 1000)

static void reset_timer_cb(void *arg) {
  (void)arg;
  esp_restart();
}

// `factory_reset` — wipe all user data (settings, credentials and passcode) and
// reboot, so the device comes back on its built-in defaults. Only reachable on
// an authenticated socket; a locked device is reset with the physical BOOT
// button instead.

void cmd_factory_reset(command_ctx_t *ctx) {
  (void)ctx->params;

  settings_erase_all();

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "reset", true);
  cmd_result(ctx, result);

  // Delay briefly so the response can be flushed to the client first.
  const esp_timer_create_args_t args = {
      .callback = reset_timer_cb,
      .name = "factory_reset",
  };
  esp_timer_handle_t timer = NULL;
  if (esp_timer_create(&args, &timer) == ESP_OK) {
    esp_timer_start_once(timer, RESET_DELAY_US);
  } else {
    esp_restart();
  }
}
