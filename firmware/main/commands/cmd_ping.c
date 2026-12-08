#include "commands.h"

#include "jsonrpc.h"

// `ping` — liveness probe. Reachable while locked; the web UI sends it when the
// link has gone quiet (most notably on the lock screen) so a half-open socket
// is still detected without the server pushing a frame every few seconds.
void cmd_ping(command_ctx_t *ctx) {
  (void)ctx->params;
  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "pong", true);
  cmd_result(ctx, result);
}
