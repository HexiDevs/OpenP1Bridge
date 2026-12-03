#include "commands.h"

// `ping` — trivial round-trip check for the browser <-> device link.

void cmd_ping(command_ctx_t *ctx) {
  (void)ctx->params;
  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "pong", true);
  cmd_result(ctx, result);
}
