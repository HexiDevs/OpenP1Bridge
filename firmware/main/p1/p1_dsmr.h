#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "p1_source.h"

// DSMR telegram parsing, kept free of ESP-IDF dependencies so it can be tested
// on the host (see firmware/test/test_dsmr.c).
//
// A telegram starts at '/' and ends with '!' followed by a 4-hex-digit CRC and
// CRLF. `p1_dsmr_parse` validates the CRC and merges every recognised OBIS
// field into `out` (fields absent from this telegram are left untouched).
// Returns true when the CRC is valid.

uint16_t p1_dsmr_crc16(const uint8_t *data, size_t len);

bool p1_dsmr_parse(const char *telegram, p1_reading_t *out);
