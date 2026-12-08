#include "commands.h"

#include "jsonrpc.h"
#include "pin_lock.h"

// `unlock` — check the UI passcode and, on success, authenticate this socket.
// Reachable while the device is locked. Params: `{pin: string}`. Always returns
// a result object (never a JSON-RPC error) so the client can tell a wrong code
// apart from a lockout:
//   {unlocked:true}
//   {unlocked:false, reason:"wrong", attempts_left:N}
//   {unlocked:false, reason:"locked_out", retry_after_s:N}

void cmd_unlock(command_ctx_t *ctx) {
  if (!pin_lock_enabled()) {
    cJSON *result = cJSON_CreateObject();
    cJSON_AddBoolToObject(result, "unlocked", true);
    cmd_result(ctx, result);
    return;
  }

  const cJSON *pin = cJSON_GetObjectItemCaseSensitive(ctx->params, "pin");
  const char *pin_str = cJSON_IsString(pin) ? pin->valuestring : "";

  int attempts_left = 0;
  int retry_after_s = 0;
  pin_lock_result_t res =
      pin_lock_verify(pin_str, &attempts_left, &retry_after_s);

  cJSON *result = cJSON_CreateObject();
  if (res == PIN_LOCK_OK) {
    pin_lock_fd_unlock(ctx->fd);
    cJSON_AddBoolToObject(result, "unlocked", true);
  } else {
    cJSON_AddBoolToObject(result, "unlocked", false);
    if (res == PIN_LOCK_RATE_LIMITED) {
      cJSON_AddStringToObject(result, "reason", "locked_out");
      cJSON_AddNumberToObject(result, "retry_after_s", retry_after_s);
    } else {
      cJSON_AddStringToObject(result, "reason", "wrong");
      cJSON_AddNumberToObject(result, "attempts_left", attempts_left);
    }
  }
  cmd_result(ctx, result);
}
