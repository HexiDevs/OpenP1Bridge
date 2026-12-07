#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cJSON.h"

// P1 source plugin interface
// --------------------------
// Every way of obtaining P1 data (the onboard DSMR UART, an ESPHome/slimmelezer
// device over MQTT, a HomeWizard meter over HTTP, Home Assistant over its REST
// API, ...) implements exactly this contract. The manager in p1.c, the status
// payload and the webapp only ever see `p1_reading_t`, so they are completely
// independent of which source is active.
//
// A plugin is fully self-contained: it owns its UART/MQTT/HTTP resources and
// runs its own task. Whenever it has a new value it calls the sink with a
// *complete* reading (plugins that receive fields separately, e.g. power and
// gas on different MQTT topics, accumulate their own state and re-send the
// merged reading). Adding a source means: one new file + one registry line in
// p1.c + one settings entry in the webapp.

typedef struct {
  bool valid;     // true once at least one field has been received
  double power_w; // signed: + import (verbruik), − export (teruglevering)
  double energy_import_kwh; // cumulative meter reading
  double energy_export_kwh; // cumulative meter reading
  double gas_m3;            // cumulative meter reading
  double voltage_v;         // phase L1
  double current_a;         // phase L1
  double voltage_l2_v;      // phase L2 (0 when the meter is single-phase)
  double voltage_l3_v;      // phase L3
  double current_l2_a;      // phase L2
  double current_l3_a;      // phase L3
  // Actual origin of this reading (e.g. "local", "homewizard", "espnow").
  // Filled in by composite sources such as the dynamic ESP-NOW source; the
  // manager falls back to the active plugin id when it is empty.
  char source[16];
  int64_t last_update_ms;   // filled in by the manager
} p1_reading_t;

// Called by a plugin whenever it has a fresh, complete reading.
typedef void (*p1_sink_fn)(const p1_reading_t *reading);

typedef struct p1_source {
  const char *id;    // stable key stored in settings, e.g. "local"
  const char *label; // human-readable name shown in the UI
  // Start acquiring data. `cfg` is the active settings object (borrowed,
  // read-only) so the plugin can read its own keys. `sink` is called from the
  // plugin's own task/context. Returns false when the configuration is invalid.
  bool (*start)(const cJSON *cfg, p1_sink_fn sink);
  // Stop acquiring and release resources. May be NULL.
  void (*stop)(void);
} p1_source_t;
