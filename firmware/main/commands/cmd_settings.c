#include "commands.h"

#include "jsonrpc.h"
#include "led.h"
#include "pin_lock.h"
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

  // The passcode rides in the settings patch; reject a malformed one here so a
  // bad value cannot be staged and silently discarded at boot.
  const cJSON *pin = cJSON_GetObjectItemCaseSensitive(ctx->params, "pin");
  if (pin && !(cJSON_IsString(pin) && pin_lock_valid_pin(pin->valuestring))) {
    cmd_error(ctx, JSONRPC_INVALID_PARAMS, "pin must be 4-6 digits");
    return;
  }

  settings_set_pending(ctx->params);

  cJSON *state = settings_state_json();
  // Broadcast a copy; ownership of `state` goes to the response.
  websocket_broadcast_event("settings", settings_state_json());
  cmd_result(ctx, state);
}
