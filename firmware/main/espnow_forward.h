#pragma once

// Meter-node service: forward the latest local P1 reading to the inverter node
// over the ESP-NOW long-range link.
void espnow_forward_start(void);
