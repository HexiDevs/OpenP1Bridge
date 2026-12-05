#pragma once

// Translate the device's runtime state (Wi-Fi, P1 data, ...) into statuses for
// the LED service. Call once at boot, after Wi-Fi and P1 are initialised.
void led_status_start(void);
