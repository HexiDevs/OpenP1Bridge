#pragma once

#include <stdbool.h>

// BOOT button behaviour.
//
// Long press : start ESP-NOW pairing (or reboot into pairing if the link is not
//              initialized yet).
//
// There is no mode switch anymore: Wi-Fi, the web UI and ESP-NOW always run.
//
// Call after NVS is initialised.
void boot_button_init(void);

// Returns and clears the one-shot "start pairing after boot" request.
bool boot_button_take_pair_request(void);
