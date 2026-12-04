#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// Start the HTTP server, register the static web-app handler and the WebSocket
// endpoint. `websocket_init()` must have been called first.
esp_err_t http_server_start(void);

// Handle to the running server (NULL before start).
httpd_handle_t http_server_handle(void);
