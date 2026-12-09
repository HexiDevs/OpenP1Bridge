#pragma once

#include <stdbool.h>
#include <stdint.h>

// Modbus RTU slave
// ----------------
// Generic half-duplex Modbus RTU server over the RS485 service. It supports the
// function codes a SunSpec/meter client uses: FC3/FC4 (read holding/input
// registers), FC6/FC16 (writes, accepted and ignored) and replies with standard
// exception codes. Register values are fetched through a caller-supplied
// callback so this file stays independent of the emulated device.

// Returns true and fills `out[0..qty-1]` when `addr..addr+qty-1` is a valid
// register range, false to answer with an illegal-data-address exception.
typedef bool (*modbus_read_fn)(uint16_t addr, uint16_t qty, uint16_t *out);

// Start the slave task. `slave_id` is this device's Modbus address (1..247).
void modbus_slave_start(uint8_t slave_id, modbus_read_fn read);

// Stop the slave task. Safe to call when not started.
void modbus_slave_stop(void);

// Timestamp (ms since boot) of the last frame addressed to us, or 0 if none.
int64_t modbus_slave_last_request_ms(void);

// Number of frames addressed to us since start.
uint32_t modbus_slave_request_count(void);
