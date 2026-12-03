#include "jsonrpc.h"

#include <string.h>

static void add_id(cJSON *obj, int id) {
  if (id == JSONRPC_NO_ID) {
    cJSON_AddNullToObject(obj, "id");
  } else {
    cJSON_AddNumberToObject(obj, "id", id);
  }
}

cJSON *jsonrpc_result_new(int id, cJSON *result) {
  cJSON *obj = cJSON_CreateObject();
  cJSON_AddStringToObject(obj, "jsonrpc", "2.0");
  add_id(obj, id);
  cJSON_AddItemToObject(obj, "result", result ? result : cJSON_CreateObject());
  return obj;
}

cJSON *jsonrpc_error_new(int id, int code, const char *message) {
  cJSON *obj = cJSON_CreateObject();
  cJSON_AddStringToObject(obj, "jsonrpc", "2.0");
  add_id(obj, id);
  cJSON *error = cJSON_AddObjectToObject(obj, "error");
  cJSON_AddNumberToObject(error, "code", code);
  cJSON_AddStringToObject(error, "message", message ? message : "error");
  return obj;
}

cJSON *jsonrpc_notification_new(const char *method, cJSON *params) {
  cJSON *obj = cJSON_CreateObject();
  cJSON_AddStringToObject(obj, "jsonrpc", "2.0");
  cJSON_AddStringToObject(obj, "method", method);
  if (params) {
    cJSON_AddItemToObject(obj, "params", params);
  }
  return obj;
}

bool jsonrpc_parse(const cJSON *root, jsonrpc_request_t *out) {
  if (!cJSON_IsObject(root) || !out) {
    return false;
  }

  const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "jsonrpc");
  if (!cJSON_IsString(version) || strcmp(version->valuestring, "2.0") != 0) {
    return false;
  }

  const cJSON *method = cJSON_GetObjectItemCaseSensitive(root, "method");
  if (!cJSON_IsString(method) || !method->valuestring) {
    return false;
  }
  if (strlen(method->valuestring) >= sizeof(out->method)) {
    return false;
  }

  memset(out, 0, sizeof(*out));
  strncpy(out->method, method->valuestring, sizeof(out->method) - 1);
  out->params = cJSON_GetObjectItemCaseSensitive(root, "params");

  const cJSON *id = cJSON_GetObjectItemCaseSensitive(root, "id");
  if (cJSON_IsNumber(id)) {
    out->has_id = true;
    out->id = (int)id->valuedouble;
  } else if (cJSON_IsString(id)) {
    // String ids are legal JSON-RPC, but this firmware only issues ints.
    return false;
  }

  return true;
}
