#pragma once

#include <stdbool.h>

#include "cJSON.h"

// JSON-RPC 2.0 helpers shared by every WebSocket command.
// https://www.jsonrpc.org/specification

enum {
  JSONRPC_PARSE_ERROR = -32700,
  JSONRPC_INVALID_REQUEST = -32600,
  JSONRPC_METHOD_NOT_FOUND = -32601,
  JSONRPC_INVALID_PARAMS = -32602,
  JSONRPC_INTERNAL_ERROR = -32603,
  // Application-specific: the request was refused because the device is
  // passcode-locked and this socket has not been unlocked yet.
  JSONRPC_LOCKED = -32001,
};

// Sentinel id used for responses that cannot be correlated to a request id
// (parse errors); it is serialised as JSON `null`.
#define JSONRPC_NO_ID (-1)

typedef struct {
  bool has_id;
  int id;
  char method[64];
  const cJSON *params; // borrowed reference into the parsed request
} jsonrpc_request_t;

// Build a response object. `result` ownership is transferred to the response.
cJSON *jsonrpc_result_new(int id, cJSON *result);

// Build an error response object.
cJSON *jsonrpc_error_new(int id, int code, const char *message);

// Build a server-initiated notification (no id). `params` ownership is
// transferred; pass NULL for no params.
cJSON *jsonrpc_notification_new(const char *method, cJSON *params);

// Validate a parsed request and extract the method/id/params. Returns false for
// a malformed JSON-RPC request.
bool jsonrpc_parse(const cJSON *root, jsonrpc_request_t *out);
