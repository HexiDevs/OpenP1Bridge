#include "commands.h"

#include "jsonrpc.h"
#include "mqtt.h"

// `set_activated` — enable or disable the bridge at runtime. Unlike
// `set_settings`, this applies immediately (it is not staged until a restart)
// and is echoed back over MQTT as `<base>/activated/state`.

void cmd_set_activated(command_ctx_t *ctx) {
  const cJSON *activated =
      cJSON_GetObjectItemCaseSensitive(ctx->params, "activated");
  if (!cJSON_IsBool(activated)) {
    cmd_error(ctx, JSONRPC_INVALID_PARAMS, "params must be {activated: bool}");
    return;
  }

  bool on = cJSON_IsTrue(activated) != 0;
  mqtt_set_activated(on);

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "activated", on);
  cmd_result(ctx, result);
}
