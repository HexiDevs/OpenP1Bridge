#pragma once

#include "cJSON.h"
#include "esp_err.h"
#include "esp_http_server.h"

// WebSocket transport for the UI. Messages are JSON-RPC 2.0 (see jsonrpc.h).

// Create the broadcast queue and TX task. Call once before the HTTP server.
void websocket_init(void);

// Register the `/ws` endpoint on a running server.
esp_err_t websocket_register(httpd_handle_t server);

// Send one JSON message to a single client (thread-safe). Used to reply to a
// request from within the httpd task.
esp_err_t websocket_send_json(int fd, const cJSON *msg);

// Queue a JSON message for delivery to every connected WebSocket client.
// Safe to call from any task; ownership of `msg` is not taken.
void websocket_broadcast_json(const cJSON *msg);

// Write the fds of the currently connected WebSocket clients (plain-HTTP
// keep-alive connections are excluded) into `fds`, up to `max`. Returns the
// number written. Safe to call from any task.
int websocket_client_fds(int *fds, int max);

// Convenience: broadcast a JSON-RPC notification. Ownership of `params` is
// transferred (pass NULL for none).
void websocket_broadcast_event(const char *method, cJSON *params);
