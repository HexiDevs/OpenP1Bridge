#include "commands.h"

#include "status.h"

// `get_status` — version, uptime, Wi-Fi and LED state. Shares its payload with
// the periodic status push (see status.c).

void cmd_get_status(command_ctx_t *ctx) {
  (void)ctx->params;
  cmd_result(ctx, status_snapshot());
}
