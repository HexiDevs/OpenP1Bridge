#include "commands.h"

#include "hardware.h"

// `get_hardware` — static board facts (chip, flash, framework, partitions,
// filesystem layout, LED and P1 UART wiring). Fetched once per connection
// instead of riding along with the periodic status push.

void cmd_get_hardware(command_ctx_t *ctx) {
  (void)ctx->params;
  cmd_result(ctx, hardware_snapshot());
}