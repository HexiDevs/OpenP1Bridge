#pragma once

#include <stdbool.h>

#include "cJSON.h"
#include "p1_source.h"

// P1 manager
// ----------
// Owns the latest reading from whichever source plugin is active and exposes it
// to the rest of the firmware in a source-agnostic shape. `p1_init()` selects
// the plugin named by the `p1Source` setting and starts it; `p1_push_start()`
// broadcasts a `p1` notification to connected clients roughly once a second.

// Select and start the configured source. Requires settings to be initialised.
void p1_init(void);

// Start a specific source instead of the configured one. Used by ESP-NOW mode,
// which must not start HTTP/MQTT sources without Wi-Fi.
void p1_init_source(const char *id);

// Runtime source switching, used by the ESP-NOW role auto-detection: the node
// first listens to the local P1 source and later becomes either the meter
// (keeps that source) or the inverter (switches to "espnow").
void p1_start_source(const char *id);
void p1_stop_source(void);

// Bridge activation: stop/clear polling and UI pushes when disabled, restart
// the automatic source when enabled again.
bool p1_is_enabled(void);
void p1_set_enabled(bool enabled);

// Snapshot of the latest reading (thread-safe copy).
p1_reading_t p1_get_reading(void);

// `{valid, power_w, energy_import_kwh, ..., power_history, gas_history}` —
// freshly allocated, caller owns. The two history arrays hold `[t_ms, value]`
// pairs: power over the last ~20 s, gas (relative to the window start) over the
// last ~10 min.
cJSON *p1_snapshot_json(void);

// Start the background task that broadcasts `p1` notifications. Call once,
// after the WebSocket server is up.
void p1_push_start(void);

// Registry access (used by the `get_p1_sources` command and the manager).
int p1_source_count(void);
const p1_source_t *p1_source_at(int index);
const p1_source_t *p1_source_by_id(const char *id);
