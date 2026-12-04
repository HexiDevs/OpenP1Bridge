#include "p1_dsmr.h"

#include <stdlib.h>
#include <string.h>

// CRC-16/ARC (reflected poly 0xA001), as used by DSMR.
uint16_t p1_dsmr_crc16(const uint8_t *data, size_t len) {
  uint16_t crc = 0;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) {
      if (crc & 1) {
        crc = (uint16_t)((crc >> 1) ^ 0xA001);
      } else {
        crc >>= 1;
      }
    }
  }
  return crc;
}

// Extract the value from a line like "1-0:1.7.0(001234.56*W)". The OBIS code is
// always the text before the first '('; when `use_last` is set the value is
// taken from the last '(' group (needed for gas, which has a timestamp group
// before the value group).
static bool parse_obis(const char *line, char *code, size_t code_len,
                       double *value, bool use_last) {
  const char *first = strchr(line, '(');
  if (!first) {
    return false;
  }

  size_t clen = (size_t)(first - line);
  if (clen == 0 || clen >= code_len) {
    return false;
  }
  memcpy(code, line, clen);
  code[clen] = '\0';

  const char *paren = use_last ? strrchr(line, '(') : first;
  const char *val = paren + 1;
  const char *end = val;
  while (*end && *end != '*' && *end != ')') {
    end++;
  }

  char tmp[32];
  size_t vlen = (size_t)(end - val);
  if (vlen == 0 || vlen >= sizeof(tmp)) {
    return false;
  }
  memcpy(tmp, val, vlen);
  tmp[vlen] = '\0';

  char *endptr = NULL;
  double parsed = strtod(tmp, &endptr);
  if (endptr == tmp) {
    return false;
  }
  *value = parsed;
  return true;
}

bool p1_dsmr_parse(const char *telegram, p1_reading_t *out) {
  if (!telegram || !out) {
    return false;
  }

  const char *bang = strchr(telegram, '!');
  if (!bang) {
    return false;
  }

  const char *crc_hex = bang + 1;
  if (strlen(crc_hex) < 4) {
    return false;
  }

  char crc_buf[5];
  memcpy(crc_buf, crc_hex, 4);
  crc_buf[4] = '\0';
  uint16_t expected = (uint16_t)strtol(crc_buf, NULL, 16);
  uint16_t actual =
      p1_dsmr_crc16((const uint8_t *)telegram, (size_t)(bang - telegram) + 1);
  if (expected != actual) {
    return false;
  }

  double power_import = 0, power_export = 0;
  double energy_import = 0, energy_export = 0;
  bool have_import = false, have_export = false;
  bool have_energy_import = false, have_energy_export = false;

  const char *cursor = telegram;
  while (cursor && *cursor) {
    const char *nl = strchr(cursor, '\n');
    size_t line_len = nl ? (size_t)(nl - cursor) : strlen(cursor);

    char line[128];
    if (line_len < sizeof(line)) {
      memcpy(line, cursor, line_len);
      line[line_len] = '\0';

      char code[24];
      double value = 0;
      // Gas lines carry a timestamp group before the value group.
      bool gas_line = strncmp(line, "0-1:24.2.1", 10) == 0;
      if (parse_obis(line, code, sizeof(code), &value, gas_line)) {
        if (strcmp(code, "1-0:1.7.0") == 0) {
          power_import = value;
          have_import = true;
        } else if (strcmp(code, "1-0:2.7.0") == 0) {
          power_export = value;
          have_export = true;
        } else if (strcmp(code, "1-0:1.8.1") == 0 ||
                   strcmp(code, "1-0:1.8.2") == 0) {
          energy_import += value;
          have_energy_import = true;
        } else if (strcmp(code, "1-0:2.8.1") == 0 ||
                   strcmp(code, "1-0:2.8.2") == 0) {
          energy_export += value;
          have_energy_export = true;
        } else if (strcmp(code, "1-0:32.7.0") == 0) {
          out->voltage_v = value;
        } else if (strcmp(code, "1-0:52.7.0") == 0) {
          out->voltage_l2_v = value;
        } else if (strcmp(code, "1-0:72.7.0") == 0) {
          out->voltage_l3_v = value;
        } else if (strcmp(code, "1-0:31.7.0") == 0) {
          out->current_a = value;
        } else if (strcmp(code, "1-0:51.7.0") == 0) {
          out->current_l2_a = value;
        } else if (strcmp(code, "1-0:71.7.0") == 0) {
          out->current_l3_a = value;
        } else if (strcmp(code, "0-1:24.2.1") == 0) {
          out->gas_m3 = value;
        }
      }
    }

    if (!nl) {
      break;
    }
    cursor = nl + 1;
  }

  if (have_import || have_export) {
    // DSMR reports instantaneous power in kW; convert to W.
    out->power_w =
        ((have_import ? power_import : 0) - (have_export ? power_export : 0)) *
        1000.0;
  }
  if (have_energy_import) {
    out->energy_import_kwh = energy_import;
  }
  if (have_energy_export) {
    out->energy_export_kwh = energy_export;
  }

  return true;
}
