#include "commands.h"

#include "jsonrpc.h"
#include "pin_lock.h"

// `get_pin_status` — whether the passcode lock is enabled. Only reachable once
// the socket is authenticated (the dispatcher refuses other methods while
// locked). Returns `{enabled: bool}`.

void cmd_get_pin_status(command_ctx_t *ctx) {
  (void)ctx->params;
  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "enabled", pin_lock_enabled());
  cmd_result(ctx, result);
}

// `set_pin` — enable or change the passcode, or disable it. Applied immediately
// (unlike the other settings). Params: `{pin: "1234"}` to enable/change, or
// `{enabled: false}` to disable. Returns `{enabled: bool}`.

void cmd_set_pin(command_ctx_t *ctx) {
  const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(ctx->params, "enabled");
  if (cJSON_IsBool(enabled) && !cJSON_IsTrue(enabled)) {
    pin_lock_disable();
    cJSON *result = cJSON_CreateObject();
    cJSON_AddBoolToObject(result, "enabled", false);
    cmd_result(ctx, result);
    return;
  }

  const cJSON *pin = cJSON_GetObjectItemCaseSensitive(ctx->params, "pin");
  if (!cJSON_IsString(pin) || !pin_lock_valid_pin(pin->valuestring)) {
    cmd_error(ctx, JSONRPC_INVALID_PARAMS, "pin must be 4-6 digits");
    return;
  }

  pin_lock_set(pin->valuestring);
  // The socket that set the passcode is trusted already; keep it unlocked so
  // enabling the lock does not immediately lock the settings screen that
  // enabled it.
  pin_lock_fd_unlock(ctx->fd);

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "enabled", true);
  cmd_result(ctx, result);
}
