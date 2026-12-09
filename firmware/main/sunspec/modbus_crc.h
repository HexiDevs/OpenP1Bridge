#pragma once

#include <stddef.h>
#include <stdint.h>

// Modbus RTU CRC-16 (polynomial 0xA001, initial value 0xFFFF, transmitted
// low byte first). Kept dependency-free so it can be unit-tested on the host.
uint16_t modbus_crc16(const uint8_t *data, size_t len);
