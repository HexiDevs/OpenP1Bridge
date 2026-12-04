#pragma once

#include "cJSON.h"

// Monitors the USB-C presence divider on the configured ADC input (GPIO16 by
// default) and reports where the board is being powered from.
//
// The hardware is USB VBUS -> D3 -> +5V with a 5.1k/5.1k divider from USB VBUS
// to the ADC pin. USB-C present therefore reads about half of VBUS (~2.5 V),
// while P1/external-only power leaves the divider at 0 V because D3 blocks the
// P1 rail. The reported `usb_voltage_mv` is the reconstructed VBUS voltage
// (ADC pin voltage x 2), not the ADC pin voltage itself. The monitor caches the
// result so status pushes never block on the ADC.

// Configure the ADC and start the periodic sampling task. Call once at boot.
void power_input_start(void);

// Snapshot of the current power-input state. The caller owns the returned
// object:
//   { "valid": bool, "source": "usb_c" | "p1" | "unknown",
//     "usb_present": bool, "usb_voltage_mv": number }
cJSON *power_input_snapshot_json(void);
