#include "commands.h"

#include "jsonrpc.h"
#include "pin_lock.h"

// `locked` — whether this socket still needs the UI passcode. Requested once
// when the client opens the WebSocket; reachable while locked, and never leaks
// anything beyond the boolean. `retry_s` carries the rate-limit state so the
// lock screen can show the remaining lockout immediately after a refresh:
// -1 when a passcode may be tried now, otherwise the seconds still to wait.
void cmd_locked(command_ctx_t *ctx) {
  (void)ctx->params;
  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "locked",
                        !pin_lock_fd_authenticated(ctx->fd));
  cJSON_AddNumberToObject(result, "retry_s", pin_lock_retry_after_s());
  cmd_result(ctx, result);
}
