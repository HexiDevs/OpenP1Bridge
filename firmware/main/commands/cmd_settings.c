#include "commands.h"

#include "jsonrpc.h"
#include "led.h"
#include "settings.h"
#include "websocket.h"

// `get_settings` / `set_settings`.
//
// set_settings only stages a pending patch (RAM); it is persisted when the
// device restarts. The new {active, pending, has_pending} state is returned and
// broadcast so other connected tabs stay in sync.

void cmd_get_settings(command_ctx_t *ctx) {
  (void)ctx->params;
  cmd_result(ctx, settings_state_json());
}

void cmd_set_settings(command_ctx_t *ctx) {
  if (!cJSON_IsObject(ctx->params)) {
    cmd_error(ctx, JSONRPC_INVALID_PARAMS, "params must be an object");
    return;
  }

  settings_set_pending(ctx->params);

  // Give the brightness slider an immediate preview. The value is still only
  // persisted when the user restarts (settings lifecycle), but seeing the LED
  // change while adjusting it is much more useful than waiting for a reboot.
  const cJSON *brightness =
      cJSON_GetObjectItemCaseSensitive(ctx->params, "ledBrightness");
  if (cJSON_IsNumber(brightness)) {
    int value = brightness->valueint;
    if (value < 0) {
      value = 0;
    } else if (value > 255) {
      value = 255;
    }
    led_set_brightness((uint8_t)value);
  }

  cJSON *state = settings_state_json();
  // Broadcast a copy; ownership of `state` goes to the response.
  websocket_broadcast_event("settings", settings_state_json());
  cmd_result(ctx, state);
}
