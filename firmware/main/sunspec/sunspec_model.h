#pragma once

#include <stdint.h>

#include "p1_source.h"

// SunSpec register-file builder
// -----------------------------
// Lays out the standard SunSpec over Modbus chain for an AC meter emulation:
//
//   "SunS" marker (2 regs)
//   Model 1  (Common)      header (2) + body (65)
//   Model 201/203 (Meter)  header (2) + body (105)
//   End marker (2 regs: ID=0xFFFF, L=0)
//
// The register array index is the Modbus PDU address, so the file is served
// unchanged by the slave for both FC3 (holding) and FC4 (input) reads. The
// builder is free of ESP-IDF and cJSON dependencies and is unit-tested on the
// host (see test/test_modbus.c).

#define SUNSPEC_MARKER_LEN 2
#define SUNSPEC_HEADER_LEN 2
#define SUNSPEC_MODEL1_LEN 65
#define SUNSPEC_METER_LEN 105

#define SUNSPEC_M1_HEADER (SUNSPEC_MARKER_LEN)                          // 2
#define SUNSPEC_M1_BODY (SUNSPEC_M1_HEADER + SUNSPEC_HEADER_LEN)        // 4
#define SUNSPEC_M1_END (SUNSPEC_M1_BODY + SUNSPEC_MODEL1_LEN)           // 69
#define SUNSPEC_METER_HEADER (SUNSPEC_M1_END)                           // 69
#define SUNSPEC_METER_BODY (SUNSPEC_METER_HEADER + SUNSPEC_HEADER_LEN)  // 71
#define SUNSPEC_METER_END (SUNSPEC_METER_BODY + SUNSPEC_METER_LEN)      // 176
#define SUNSPEC_TOTAL_REGS (SUNSPEC_METER_END + SUNSPEC_HEADER_LEN)     // 178

// Meter model body offsets (relative to SUNSPEC_METER_BODY).
#define SUNSPEC_M_A 0
#define SUNSPEC_M_APHA 1
#define SUNSPEC_M_APHB 2
#define SUNSPEC_M_APHC 3
#define SUNSPEC_M_A_SF 4
#define SUNSPEC_M_PHV 5
#define SUNSPEC_M_PHV_A 6
#define SUNSPEC_M_PHV_B 7
#define SUNSPEC_M_PHV_C 8
#define SUNSPEC_M_PPV 9
#define SUNSPEC_M_PPV_AB 10
#define SUNSPEC_M_PPV_BC 11
#define SUNSPEC_M_PPV_CA 12
#define SUNSPEC_M_V_SF 13
#define SUNSPEC_M_HZ 14
#define SUNSPEC_M_HZ_SF 15
#define SUNSPEC_M_W 16
#define SUNSPEC_M_WPHA 17
#define SUNSPEC_M_WPHB 18
#define SUNSPEC_M_WPHC 19
#define SUNSPEC_M_W_SF 20
#define SUNSPEC_M_VA 21
#define SUNSPEC_M_VA_SF 25
#define SUNSPEC_M_VAR 26
#define SUNSPEC_M_VAR_SF 30
#define SUNSPEC_M_PF 31
#define SUNSPEC_M_PF_SF 35
#define SUNSPEC_M_TOTWHEXP 36
#define SUNSPEC_M_TOTWHIMP 44
#define SUNSPEC_M_TOTWH_SF 52
#define SUNSPEC_M_TOTVAHEXP 53
#define SUNSPEC_M_TOTVAHIMP 61
#define SUNSPEC_M_TOTVAH_SF 69
#define SUNSPEC_M_TOTVARH_SF 102
#define SUNSPEC_M_EVT 103

// Scale factors the bridge advertises (engineering value = raw * 10^SF).
#define SUNSPEC_SF_A (-1)
#define SUNSPEC_SF_V (-1)
#define SUNSPEC_SF_HZ (-2)
#define SUNSPEC_SF_W (0)
#define SUNSPEC_SF_VA (0)
#define SUNSPEC_SF_VAR (0)
#define SUNSPEC_SF_PF (-3)
#define SUNSPEC_SF_TOTWH (0)

// Fill `regs` (must hold SUNSPEC_TOTAL_REGS entries) with the full chain for the
// given reading. `meter_did` is 201 (single phase) or 203 (three phase wye).
// `manufacturer`/`model`/`serial` are ASCII strings (serial is 32 chars max).
void sunspec_build(uint16_t *regs, const p1_reading_t *reading,
                   uint16_t meter_did, const char *manufacturer,
                   const char *model, const char *serial,
                   uint16_t device_address);

// Round `value * 10^sf` to a signed 16-bit register, clamped to the int16 range.
int16_t sunspec_scale_i16(double value, int sf);

// Write `words` 16-bit big-endian words of an ASCII string, zero-padded.
void sunspec_put_string(uint16_t *regs, uint16_t off, const char *s,
                        uint16_t words);
