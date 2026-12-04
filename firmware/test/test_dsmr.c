// Host-side unit test for the DSMR telegram parser.
//
//   gcc -I firmware/main/p1 -I
//   firmware/managed_components/espressif__cjson/cJSON \
//       firmware/test/test_dsmr.c firmware/main/p1/p1_dsmr.c -o /tmp/test_dsmr
//       && /tmp/test_dsmr
//
// No ESP-IDF dependencies: p1_dsmr.c only needs p1_source.h (for p1_reading_t).

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "p1_dsmr.h"

static void append_crc(char *telegram) {
  size_t len = strlen(telegram); // telegram currently ends with '!'
  uint16_t crc = p1_dsmr_crc16((const uint8_t *)telegram, len);
  sprintf(telegram + len, "%04X\r\n", crc);
}

// Mirror of the framing state machine in p1_source_local.c: a telegram starts
// at '/' and ends at the newline that follows '!' + 4 hex CRC digits. The body
// contains many newlines, so ending on the first '\n' would truncate it.
static int feed_stream(const char *stream, size_t n, p1_reading_t *out) {
  char telegram[2048];
  size_t len = 0;
  bool in_telegram = false, saw_bang = false;
  int crc_hex = 0, parsed = 0;
  for (size_t i = 0; i < n; i++) {
    char c = stream[i];
    if (!in_telegram) {
      if (c == '/') {
        in_telegram = true;
        saw_bang = false;
        crc_hex = 0;
        len = 0;
        telegram[len++] = c;
      }
      continue;
    }
    if (len < sizeof(telegram) - 1)
      telegram[len++] = c;
    if (c == '!') {
      saw_bang = true;
      crc_hex = 0;
    } else if (saw_bang && crc_hex < 4) {
      if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
          (c >= 'a' && c <= 'f'))
        crc_hex++;
      else
        saw_bang = false;
    }
    if (c == '\n' && saw_bang && crc_hex == 4) {
      telegram[len] = '\0';
      if (p1_dsmr_parse(telegram, out))
        parsed++;
      in_telegram = false;
      saw_bang = false;
      crc_hex = 0;
      len = 0;
    }
  }
  return parsed;
}

int main(void) {
  char telegram[1024];
  strcpy(telegram, "/ISK5\\2MT382-1000\r\n"
                   "\r\n"
                   "1-3:0.2.8(50)\r\n"
                   "0-0:1.0.0(210101120000S)\r\n"
                   "1-0:1.8.1(00123.456*kWh)\r\n"
                   "1-0:1.8.2(00045.678*kWh)\r\n"
                   "1-0:2.8.1(00010.000*kWh)\r\n"
                   "1-0:2.8.2(00005.000*kWh)\r\n"
                   "1-0:1.7.0(0001.234*kW)\r\n"
                   "1-0:2.7.0(0000.100*kW)\r\n"
                   "1-0:32.7.0(230.1*V)\r\n"
                   "1-0:52.7.0(229.8*V)\r\n"
                   "1-0:72.7.0(231.2*V)\r\n"
                   "1-0:31.7.0(001.5*A)\r\n"
                   "1-0:51.7.0(002.5*A)\r\n"
                   "1-0:71.7.0(000.5*A)\r\n"
                   "0-1:24.2.1(210101120000S)(00123.456*m3)\r\n"
                   "!");
  append_crc(telegram);

  p1_reading_t r = {0};
  assert(p1_dsmr_parse(telegram, &r));
  printf("power_w=%.3f import=%.3f export=%.3f gas=%.3f volt=%.1f amp=%.1f\n",
         r.power_w, r.energy_import_kwh, r.energy_export_kwh, r.gas_m3,
         r.voltage_v, r.current_a);

  assert(r.power_w > 1133.9 && r.power_w < 1134.1); // 1234 - 100 W
  assert(r.energy_import_kwh > 169.13 && r.energy_import_kwh < 169.14);
  assert(r.energy_export_kwh > 14.99 && r.energy_export_kwh < 15.01);
  assert(r.gas_m3 > 123.45 && r.gas_m3 < 123.46); // not the timestamp
  assert(r.voltage_v > 230.0 && r.voltage_v < 230.2);
  assert(r.current_a > 1.4 && r.current_a < 1.6);
  assert(r.voltage_l2_v > 229.7 && r.voltage_l2_v < 229.9);
  assert(r.voltage_l3_v > 231.1 && r.voltage_l3_v < 231.3);
  assert(r.current_l2_a > 2.4 && r.current_l2_a < 2.6);
  assert(r.current_l3_a > 0.4 && r.current_l3_a < 0.6);

  // A corrupted telegram must fail CRC validation.
  char bad[1024];
  strcpy(bad, telegram);
  bad[20] = '9';
  p1_reading_t r2 = {0};
  assert(!p1_dsmr_parse(bad, &r2));

  // Framing: the full telegram (with its many internal newlines) must be
  // reassembled and parsed exactly once from a raw byte stream.
  p1_reading_t r3 = {0};
  int parsed = feed_stream(telegram, strlen(telegram), &r3);
  assert(parsed == 1);
  assert(r3.power_w > 1133.9 && r3.power_w < 1134.1);
  assert(r3.gas_m3 > 123.45 && r3.gas_m3 < 123.46);

  printf("all DSMR parser assertions passed\n");
  return 0;
}
