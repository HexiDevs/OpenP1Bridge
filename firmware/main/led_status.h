#pragma once

// Translate the device's runtime state (Wi-Fi, P1 data, ...) into statuses for
// the LED service. Start it early at boot, after led_init(), so the amber
// boot/connecting state is visible before Wi-Fi and P1 are ready.
void led_status_start(void);
