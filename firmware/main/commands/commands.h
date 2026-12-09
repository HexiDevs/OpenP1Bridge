#pragma once

#include <stdbool.h>

#include "cJSON.h"

// Context handed to every command handler.
//
// A handler either calls cmd_result() with a freshly-built cJSON result (whose
// ownership is transferred), or cmd_error() to fail the request.
typedef struct {
  int id;
  bool has_id;
  int fd;              // WebSocket descriptor the request arrived on
  const cJSON *params; // borrowed; may be NULL
  cJSON *result;       // set by cmd_result()
  bool failed;         // set by cmd_error()
  int error_code;
  const char *error_message;
  // Set by a handler that will send its own response later (from a worker
  // task). The dispatcher then sends nothing and does not free `result`.
  bool deferred;
} command_ctx_t;

void cmd_result(command_ctx_t *ctx, cJSON *result);
void cmd_error(command_ctx_t *ctx, int code, const char *message);

// Parse a JSON-RPC request, route it to the matching handler and send the
// response back over the WebSocket at `fd`.
void commands_dispatch(int fd, const char *text);
