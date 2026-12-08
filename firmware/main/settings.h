#pragma once

#include <stdbool.h>

#include "cJSON.h"

// Settings lifecycle
// ------------------
// `active`  : values loaded from NVS at boot (fallback: built-in defaults).
//            Only these are applied to the hardware.
// `pending` : a RAM-only patch staged by `set_settings`. It never changes live
//            behaviour; it is committed to NVS when the device restarts.

// Load the active settings from NVS (seeding defaults when absent) and reset
// the pending patch. Requires NVS to be initialised first.
void settings_init(void);

// Borrowed references to the live objects. Do not free.
const cJSON *settings_get_active(void);
const cJSON *settings_get_pending(void);
bool settings_has_pending(void);

// Deep-merge `patch` (must be a JSON object) into the pending set.
void settings_set_pending(const cJSON *patch);

// Merge pending into active, persist active to NVS and clear pending.
// Returns false when the NVS write fails.
bool settings_commit_and_save(void);

// Erase the persisted settings namespace (used by the factory reset). The
// in-RAM copies are left untouched; the caller is expected to reboot.
void settings_erase_all(void);

// Canonical `{active, pending, has_pending}` object. Caller owns the result.
cJSON *settings_state_json(void);

// Typed lookups against the active settings.
const char *settings_get_string(const char *key, const char *fallback);
int settings_get_int(const char *key, int fallback);
bool settings_get_bool(const char *key, bool fallback);
