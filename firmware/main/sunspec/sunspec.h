#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cJSON.h"
#include "p1_source.h"

// SunSpec / Modbus meter emulation
// --------------------------------
// The bridge presents itself on RS485 as a Modbus meter that an inverter polls.
// Each supported inverter/brand is a *profile* (one file per type) exposing the
// same interface, so nothing in the manager, the status payload or the webapp
// is brand-specific: adding a profile is one new file plus one registry row in
// sunspec.c and one entry in the webapp's sunspecTypeFields map.
//
// A profile owns a register file rebuilt from the latest P1 reading and the
// generic Modbus slave (modbus_slave.c) serves FC3/FC4 reads from it. The
// active profile is the `sunspecType` setting; parity comes from
// `sunspecParity`, the baud rate is auto-detected, and the Modbus address is
// either auto-detected or taken from `sunspecId`.

typedef struct meter_profile {
  const char *id;       // stable key stored in settings, e.g. "solaredge"
  const char *label;    // human-readable name shown in the UI
  const char *protocol; // short protocol description, e.g. "SunSpec"
  // Prepare static registers. `cfg` is the active settings object (borrowed,
  // read-only). Returns false when the configuration is invalid.
  bool (*start)(const cJSON *cfg);
  // Release resources. May be NULL.
  void (*stop)(void);
  // Rebuild the dynamic registers from a fresh reading.
  void (*on_reading)(const p1_reading_t *reading);
  // Borrow the register file to serve: `*base` is the Modbus PDU address of the
  // first register, `*count` the number of registers.
  const uint16_t *(*map)(uint16_t *base, uint16_t *count);
} meter_profile_t;

// Select and start the configured profile. Requires settings to be initialised.
// Leaves RS485 idle when the profile is "none" or cannot start. Call once
// during boot.
void sunspec_start(void);

// Enable or disable the SunSpec/Modbus emulation at runtime. Disabling stops
// the Modbus slave and pauses the register poll task.
void sunspec_set_enabled(bool enabled);

// `{active, type, label, protocol, slave_id, auto_id, baud, parity, state,
//   last_request_age_ms}` — freshly allocated, caller owns.
cJSON *sunspec_snapshot_json(void);

// Registry access (used by the `get_sunspec_types` command and the manager).
int sunspec_type_count(void);
const meter_profile_t *sunspec_type_at(int index);
const meter_profile_t *sunspec_type_by_id(const char *id);

// Build a SunSpec meter register file into `regs` (SUNSPEC_TOTAL_REGS entries)
// using the configured identity, address and phase mode. Shared by the SunSpec
// profiles. The register layout lives in sunspec_model.h/.c.
void sunspec_meter_build(uint16_t *regs, const p1_reading_t *reading);
