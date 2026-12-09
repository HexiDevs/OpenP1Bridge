// Host unit test for the pure logic behind the SunSpec/meter emulation:
// the Modbus CRC-16 and the SunSpec register-file layout. Build it with the
// command in firmware/README.md (it needs no ESP-IDF):
//
//   gcc -I main -I main/p1 -I main/sunspec
//       -I managed_components/espressif__cjson/cJSON
//       test/test_modbus.c main/sunspec/modbus_crc.c
//       main/sunspec/sunspec_model.c -o /tmp/test_modbus && /tmp/test_modbus

#include <stdio.h>
#include <string.h>

#include "modbus_crc.h"
#include "sunspec_model.h"

static int failures;

#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                            \
    }                                                        \
  } while (0)

static void test_crc(void) {
  // Classic example: request 01 03 00 00 00 0A -> CRC C5 CD (0xCDC5).
  const uint8_t req[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x0A};
  CHECK(modbus_crc16(req, sizeof(req)) == 0xCDC5);
}

static void test_scale(void) {
  CHECK(sunspec_scale_i16(230.0, -1) == 2300);
  CHECK(sunspec_scale_i16(50.0, -2) == 5000);
  CHECK(sunspec_scale_i16(5000.0, 0) == 5000);
  CHECK(sunspec_scale_i16(100000.0, 0) == 32767);   // clamped high
  CHECK(sunspec_scale_i16(-100000.0, 0) == -32768); // clamped low
}

static void test_layout(void) {
  p1_reading_t r;
  memset(&r, 0, sizeof(r));
  r.valid = true;
  r.power_w = 5000.0;
  r.energy_import_kwh = 1234.5;
  r.energy_export_kwh = 234.5;
  r.voltage_v = 230.0;
  r.current_a = 21.7;

  uint16_t regs[SUNSPEC_TOTAL_REGS];
  sunspec_build(regs, &r, 203, "OpenP1Bridge", "OpenP1Bridge", "OBP123", 2);

  // "SunS" marker.
  CHECK(regs[0] == 0x5375);
  CHECK(regs[1] == 0x6E53);

  // Model 1 header (ID 1, length 65).
  CHECK(regs[SUNSPEC_M1_HEADER] == 1);
  CHECK(regs[SUNSPEC_M1_HEADER + 1] == SUNSPEC_MODEL1_LEN);

  // Meter header (DID 203, length 105).
  CHECK(regs[SUNSPEC_METER_HEADER] == 203);
  CHECK(regs[SUNSPEC_METER_HEADER + 1] == SUNSPEC_METER_LEN);

  // Signed active power: +5000 W at W, with W_SF = 0.
  uint16_t *m = regs + SUNSPEC_METER_BODY;
  CHECK((int16_t)m[SUNSPEC_M_W] == 5000);
  CHECK((int16_t)m[SUNSPEC_M_W_SF] == SUNSPEC_SF_W);
  CHECK((int16_t)m[SUNSPEC_M_A_SF] == SUNSPEC_SF_A);

  // Imported energy accumulator (acc32, high word first): 1 234 500 Wh.
  uint32_t imp = ((uint32_t)m[SUNSPEC_M_TOTWHIMP] << 16) |
                 m[SUNSPEC_M_TOTWHIMP + 1];
  CHECK(imp == 1234500);

  // End marker.
  CHECK(regs[SUNSPEC_METER_END] == 0xFFFF);
  CHECK(regs[SUNSPEC_METER_END + 1] == 0);

  // Negative power is preserved as a signed value.
  r.power_w = -1500.0;
  sunspec_build(regs, &r, 203, "m", "m", "s", 2);
  CHECK((int16_t)m[SUNSPEC_M_W] == -1500);
}

int main(void) {
  test_crc();
  test_scale();
  test_layout();
  if (failures == 0) {
    printf("OK: all SunSpec/Modbus checks passed\n");
    return 0;
  }
  printf("%d check(s) failed\n", failures);
  return 1;
}
