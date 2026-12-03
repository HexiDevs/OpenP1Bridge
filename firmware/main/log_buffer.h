#pragma once

#include <stdbool.h>

#include "cJSON.h"

// In-memory log capture.
//
// ESP-IDF logs go to the UART via the vprintf hook. This module installs a
// wrapper that also appends every formatted line to a fixed-size ring buffer,
// so the web UI can show recent logs without a serial connection. The UART
// output is unchanged.
//
// Call `log_buffer_init()` once, early in boot (before most logging happens).

void log_buffer_init(void);

// Start the task that broadcasts new log lines to connected WebSocket clients
// as `log` notifications. Call once, after the WebSocket server is up.
void log_push_start(void);

// Enable or disable live log streaming globally. When disabled the push task
// stays idle (no broadcasts).
void log_set_live(bool enabled);

// Return the buffered log lines as a JSON array of strings (oldest first).
// Freshly allocated; the caller owns it.
cJSON *log_buffer_json(void);
