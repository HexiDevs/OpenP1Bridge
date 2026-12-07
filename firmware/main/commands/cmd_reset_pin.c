#include "commands.h"

#include "jsonrpc.h"
#include "pin_lock.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"

#define RESET_DELAY_US (500 * 1000)

static void reset_timer_cb(void *arg) {
  (void)arg;
  esp_restart();
}

// `reset_pin` — the "forgot passcode" escape hatch. Erases all user data
// (settings and passcode) and reboots, so the device comes back without a lock.
// Reachable while locked by design; this is intentionally destructive.

void cmd_reset_pin(command_ctx_t *ctx) {
  (void)ctx->params;

  pin_lock_factory_reset();

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "reset", true);
  cmd_result(ctx, result);

  // Delay briefly so the response can be flushed to the client first.
  const esp_timer_create_args_t args = {
      .callback = reset_timer_cb,
      .name = "reset_pin",
  };
  esp_timer_handle_t timer = NULL;
  if (esp_timer_create(&args, &timer) == ESP_OK) {
    esp_timer_start_once(timer, RESET_DELAY_US);
  } else {
    esp_restart();
  }
}
