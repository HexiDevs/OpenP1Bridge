#include "commands.h"

#include "cJSON.h"
#include "jsonrpc.h"
#include "log_buffer.h"

// `get_logs` — recent firmware log lines captured in RAM (oldest first), so the
// web UI can show them without a serial connection.

void cmd_get_logs(command_ctx_t *ctx) {
  (void)ctx->params;
  cmd_result(ctx, log_buffer_json());
}

// `set_logs_live` — enable/disable live log streaming globally. Params:
// `{enabled: bool}`. Returns `{enabled: bool}`.

void cmd_set_logs_live(command_ctx_t *ctx) {
  const cJSON *enabled =
      cJSON_GetObjectItemCaseSensitive(ctx->params, "enabled");
  if (!cJSON_IsBool(enabled)) {
    cmd_error(ctx, JSONRPC_INVALID_PARAMS, "params must be {enabled: bool}");
    return;
  }
  bool on = cJSON_IsTrue(enabled) != 0;
  log_set_live(on);

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "enabled", on);
  cmd_result(ctx, result);
}
