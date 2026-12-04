#include "commands.h"

#include "jsonrpc.h"
#include "p1.h"

// `get_p1_sources` — the list of P1 source plugins the firmware supports, so
// the webapp can render the source picker without hardcoding it. Each entry is
// `{id, label}`.

void cmd_get_p1_sources(command_ctx_t *ctx) {
  (void)ctx->params;

  cJSON *sources = cJSON_CreateArray();
  for (int i = 0; i < p1_source_count(); i++) {
    const p1_source_t *src = p1_source_at(i);
    if (!src) {
      continue;
    }
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "id", src->id);
    cJSON_AddStringToObject(entry, "label", src->label ? src->label : src->id);
    cJSON_AddItemToArray(sources, entry);
  }

  cmd_result(ctx, sources);
}
