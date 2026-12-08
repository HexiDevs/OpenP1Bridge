#include "commands.h"

#include "jsonrpc.h"
#include "pin_lock.h"

// `locked` — whether this socket still needs the UI passcode. Requested once
// when the client opens the WebSocket; reachable while locked, and never leaks
// anything beyond the boolean.
void cmd_locked(command_ctx_t *ctx) {
  (void)ctx->params;
  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "locked",
                        !pin_lock_fd_authenticated(ctx->fd));
  cmd_result(ctx, result);
}
