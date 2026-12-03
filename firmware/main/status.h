#pragma once

#include "cJSON.h"

// Device status payload shared by the `get_status` command and the periodic
// WebSocket push, so both always report exactly the same shape.
//
// Returns a freshly allocated object (version, uptime, Wi-Fi, LED); the caller
// owns it.
cJSON *status_snapshot(void);

// Start a background task that broadcasts the status to every connected
// WebSocket client every few seconds, and pushes one snapshot immediately to
// each client as it connects. Call once, after the HTTP/WebSocket server is up.
void status_push_start(void);
