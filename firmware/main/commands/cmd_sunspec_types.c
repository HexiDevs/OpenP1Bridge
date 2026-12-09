#include "commands.h"

#include "jsonrpc.h"
#include "sunspec.h"

// `get_sunspec_types` — the list of SunSpec/meter emulation profiles the
// firmware supports, so the webapp can render the type picker without hardcoding
// it. Each entry is `{id, label, protocol}`.

void cmd_get_sunspec_types(command_ctx_t *ctx) {
  (void)ctx->params;

  cJSON *types = cJSON_CreateArray();
  for (int i = 0; i < sunspec_type_count(); i++) {
    const meter_profile_t *p = sunspec_type_at(i);
    if (!p) {
      continue;
    }
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "id", p->id);
    cJSON_AddStringToObject(entry, "label", p->label ? p->label : p->id);
    cJSON_AddStringToObject(entry, "protocol", p->protocol ? p->protocol : "");
    cJSON_AddItemToArray(types, entry);
  }

  cmd_result(ctx, types);
}
