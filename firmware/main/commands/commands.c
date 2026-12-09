#include "commands.h"

#include <string.h>

#include "app_config.h"
#include "jsonrpc.h"
#include "pin_lock.h"
#include "websocket.h"

#include "esp_log.h"

static const char *TAG = APP_LOG_TAG;

// One handler per command. Adding a command means adding a file and one row
// below.
extern void cmd_get_status(command_ctx_t *ctx);
extern void cmd_get_hardware(command_ctx_t *ctx);
extern void cmd_get_settings(command_ctx_t *ctx);
extern void cmd_set_settings(command_ctx_t *ctx);
extern void cmd_wifi_scan(command_ctx_t *ctx);
extern void cmd_get_p1_sources(command_ctx_t *ctx);
extern void cmd_get_sunspec_types(command_ctx_t *ctx);
extern void cmd_get_logs(command_ctx_t *ctx);
extern void cmd_set_logs_live(command_ctx_t *ctx);
extern void cmd_discover_p1(command_ctx_t *ctx);
extern void cmd_list_ha_entities(command_ctx_t *ctx);
extern void cmd_espnow_start_pairing(command_ctx_t *ctx);
extern void cmd_espnow_clear_pairing(command_ctx_t *ctx);
extern void cmd_set_activated(command_ctx_t *ctx);
extern void cmd_restart(command_ctx_t *ctx);
extern void cmd_unlock(command_ctx_t *ctx);
extern void cmd_locked(command_ctx_t *ctx);
extern void cmd_ping(command_ctx_t *ctx);
extern void cmd_factory_reset(command_ctx_t *ctx);

typedef struct {
  const char *method;
  void (*handler)(command_ctx_t *ctx);
} command_entry_t;

static const command_entry_t k_commands[] = {
    {"get_status", cmd_get_status},
    {"get_hardware", cmd_get_hardware},
    {"get_settings", cmd_get_settings},
    {"set_settings", cmd_set_settings},
    {"wifi_scan", cmd_wifi_scan},
    {"get_p1_sources", cmd_get_p1_sources},
    {"get_sunspec_types", cmd_get_sunspec_types},
    {"get_logs", cmd_get_logs},
    {"set_logs_live", cmd_set_logs_live},
    {"discover_p1", cmd_discover_p1},
    {"list_ha_entities", cmd_list_ha_entities},
    {"espnow_start_pairing", cmd_espnow_start_pairing},
    {"espnow_clear_pairing", cmd_espnow_clear_pairing},
    {"set_activated", cmd_set_activated},
    {"restart", cmd_restart},
    {"unlock", cmd_unlock},
    {"locked", cmd_locked},
    {"ping", cmd_ping},
    {"factory_reset", cmd_factory_reset},
};

static const size_t k_commands_count =
    sizeof(k_commands) / sizeof(k_commands[0]);

// The only methods reachable while the device is passcode-locked and this
// socket has not been unlocked yet. `locked` and `ping` are the client's
// read-only probes (state + liveness); `unlock` authenticates. A factory reset
// is only available after unlocking, or through the physical BOOT button.
static bool method_allowed_when_locked(const char *method) {
  return strcmp(method, "unlock") == 0 || strcmp(method, "locked") == 0 ||
         strcmp(method, "ping") == 0;
}

void cmd_result(command_ctx_t *ctx, cJSON *result) {
  ctx->result = result;
  ctx->failed = false;
}

void cmd_error(command_ctx_t *ctx, int code, const char *message) {
  ctx->failed = true;
  ctx->error_code = code;
  ctx->error_message = message;
}

static void send_error(int fd, int id, int code, const char *message) {
  cJSON *resp = jsonrpc_error_new(id, code, message);
  websocket_send_json(fd, resp);
  cJSON_Delete(resp);
}

void commands_dispatch(int fd, const char *text) {
  cJSON *root = cJSON_Parse(text);
  if (!root) {
    ESP_LOGW(TAG, "Failed to parse command: %s", text);
    send_error(fd, JSONRPC_NO_ID, JSONRPC_PARSE_ERROR, "Parse error");
    return;
  }

  jsonrpc_request_t req;
  if (!jsonrpc_parse(root, &req)) {
    send_error(fd, JSONRPC_NO_ID, JSONRPC_INVALID_REQUEST, "Invalid Request");
    cJSON_Delete(root);
    return;
  }

  // While passcode-locked, only the unlock/locked/ping probes are reachable
  // and everything else is refused before it can leak any data.
  if (!pin_lock_fd_authenticated(fd) && !method_allowed_when_locked(req.method)) {
    ESP_LOGW(TAG, "Refused '%s' on locked socket (fd=%d)", req.method, fd);
    send_error(fd, req.has_id ? req.id : JSONRPC_NO_ID, JSONRPC_LOCKED,
               "Device locked");
    cJSON_Delete(root);
    return;
  }

  void (*handler)(command_ctx_t *) = NULL;
  for (size_t i = 0; i < k_commands_count; i++) {
    if (strcmp(k_commands[i].method, req.method) == 0) {
      handler = k_commands[i].handler;
      break;
    }
  }

  if (!handler) {
    ESP_LOGW(TAG, "Unknown method: %s", req.method);
    send_error(fd, req.has_id ? req.id : JSONRPC_NO_ID,
               JSONRPC_METHOD_NOT_FOUND, "Method not found");
    cJSON_Delete(root);
    return;
  }

  command_ctx_t ctx = {
      .id = req.id,
      .has_id = req.has_id,
      .fd = fd,
      .params = req.params,
  };
  handler(&ctx);

  // A deferred handler (e.g. one that needs a long network call) replies from
  // its own worker task so it does not block the HTTP/WebSocket server.
  if (ctx.deferred) {
    cJSON_Delete(ctx.result);
    cJSON_Delete(root);
    return;
  }

  if (ctx.has_id) {
    cJSON *resp;
    if (ctx.failed) {
      if (ctx.result) {
        cJSON_Delete(ctx.result);
      }
      resp = jsonrpc_error_new(ctx.id, ctx.error_code, ctx.error_message);
    } else {
      resp = jsonrpc_result_new(ctx.id, ctx.result);
    }
    websocket_send_json(fd, resp);
    cJSON_Delete(resp);
  } else if (ctx.result) {
    // Notification produced a result; nothing to send it to.
    cJSON_Delete(ctx.result);
  }

  cJSON_Delete(root);
}
