#pragma once

#include <stdbool.h>

// Boot-button driven mode switch and pairing trigger.
//
// Short press : toggle Wi-Fi mode <-> ESP-NOW link mode, then reboot.
// Long press  : reboot into ESP-NOW pairing mode (purple breathe).
//
// Call after NVS is initialised.
void boot_button_init(void);

// True when the persisted Wi-Fi mode flag is set (false = ESP-NOW link mode).
bool boot_button_config_mode(void);

// Returns and clears the one-shot "enter pairing mode" request.
bool boot_button_take_pair_request(void);
