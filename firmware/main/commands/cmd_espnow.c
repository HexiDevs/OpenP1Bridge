#include "commands.h"

#include "espnow_link.h"
#include "jsonrpc.h"

// `espnow_start_pairing` — open a pairing window on demand.
void cmd_espnow_start_pairing(command_ctx_t *ctx) {
  (void)ctx->params;

  if (!espnow_link_is_active()) {
    cmd_error(ctx, JSONRPC_INTERNAL_ERROR, "ESP-NOW is not active");
    return;
  }

  espnow_link_start_pairing();

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "pairing", true);
  cmd_result(ctx, result);
}

// `espnow_clear_pairing` — remove the stored peer and key.
void cmd_espnow_clear_pairing(command_ctx_t *ctx) {
  (void)ctx->params;

  esp_err_t err = espnow_link_clear_pairing();
  if (err != ESP_OK) {
    cmd_error(ctx, JSONRPC_INTERNAL_ERROR, esp_err_to_name(err));
    return;
  }

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "paired", false);
  cmd_result(ctx, result);
}
