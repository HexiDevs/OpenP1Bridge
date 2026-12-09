#include "sunspec_model.h"

#include <stddef.h>
#include <string.h>

#include "app_config.h"

static void put_i16(uint16_t *regs, uint16_t off, double value, int sf) {
  regs[off] = (uint16_t)sunspec_scale_i16(value, sf);
}

static void put_u32(uint16_t *regs, uint16_t off, double value) {
  uint32_t v = value > 0 ? (uint32_t)(value + 0.5) : 0;
  regs[off] = (uint16_t)(v >> 16);
  regs[off + 1] = (uint16_t)(v & 0xFFFF);
}

int16_t sunspec_scale_i16(double value, int sf) {
  double scaled = value;
  // raw = engineering * 10^(-sf).
  if (sf < 0) {
    for (int i = 0; i < -sf; i++) {
      scaled *= 10.0;
    }
  } else if (sf > 0) {
    for (int i = 0; i < sf; i++) {
      scaled /= 10.0;
    }
  }
  long v = (long)(scaled >= 0 ? scaled + 0.5 : scaled - 0.5);
  if (v > 32767) {
    v = 32767;
  } else if (v < -32768) {
    v = -32768;
  }
  return (int16_t)v;
}

void sunspec_put_string(uint16_t *regs, uint16_t off, const char *s,
                        uint16_t words) {
  size_t len = s ? strlen(s) : 0;
  for (uint16_t i = 0; i < words; i++) {
    size_t idx = (size_t)i * 2;
    uint8_t hi = idx < len ? (uint8_t)s[idx] : 0;
    uint8_t lo = (idx + 1) < len ? (uint8_t)s[idx + 1] : 0;
    regs[off + i] = (uint16_t)((hi << 8) | lo);
  }
}

void sunspec_build(uint16_t *regs, const p1_reading_t *reading,
                   uint16_t meter_did, const char *manufacturer,
                   const char *model, const char *serial,
                   uint16_t device_address) {
  memset(regs, 0, sizeof(uint16_t) * SUNSPEC_TOTAL_REGS);

  // "SunS" identifier (ASCII 'S','u','n','S' as two big-endian words).
  regs[0] = 0x5375;
  regs[1] = 0x6E53;

  // Model 1 (Common), length 65: Mn(16) Md(16) Opt(8) Vr(8) SN(16) DA(1).
  regs[SUNSPEC_M1_HEADER] = 1;
  regs[SUNSPEC_M1_HEADER + 1] = SUNSPEC_MODEL1_LEN;
  sunspec_put_string(regs, SUNSPEC_M1_BODY, manufacturer, 16);
  sunspec_put_string(regs, SUNSPEC_M1_BODY + 16, model, 16);
  sunspec_put_string(regs, SUNSPEC_M1_BODY + 32, "Export+Import", 8);
  sunspec_put_string(regs, SUNSPEC_M1_BODY + 40, APP_VERSION, 8);
  sunspec_put_string(regs, SUNSPEC_M1_BODY + 48, serial, 16);
  regs[SUNSPEC_M1_BODY + 64] = device_address;

  // Meter model (201 single phase / 203 three phase wye), length 105.
  regs[SUNSPEC_METER_HEADER] = meter_did;
  regs[SUNSPEC_METER_HEADER + 1] = SUNSPEC_METER_LEN;

  uint16_t *m = regs + SUNSPEC_METER_BODY;
  int phases = (meter_did == 203) ? 3 : 1;

  double a[3] = {reading->current_a, reading->current_l2_a,
                 reading->current_l3_a};
  double v[3] = {reading->voltage_v, reading->voltage_l2_v,
                 reading->voltage_l3_v};
  if (phases == 1) {
    a[1] = a[2] = 0;
    v[1] = v[2] = 0;
  }
  double a_tot = a[0] + a[1] + a[2];
  double v_avg = (v[0] + v[1] + v[2]) / (phases == 3 ? 3.0 : 1.0);
  double w = reading->power_w;
  double w_ph = w / phases;

  put_i16(m, SUNSPEC_M_A, a_tot, SUNSPEC_SF_A);
  put_i16(m, SUNSPEC_M_APHA, a[0], SUNSPEC_SF_A);
  put_i16(m, SUNSPEC_M_APHB, a[1], SUNSPEC_SF_A);
  put_i16(m, SUNSPEC_M_APHC, a[2], SUNSPEC_SF_A);
  m[SUNSPEC_M_A_SF] = (uint16_t)(int16_t)SUNSPEC_SF_A;

  put_i16(m, SUNSPEC_M_PHV, v_avg, SUNSPEC_SF_V);
  put_i16(m, SUNSPEC_M_PHV_A, v[0], SUNSPEC_SF_V);
  put_i16(m, SUNSPEC_M_PHV_B, v[1], SUNSPEC_SF_V);
  put_i16(m, SUNSPEC_M_PHV_C, v[2], SUNSPEC_SF_V);
  const double SQRT3 = 1.7320508075688772;
  if (phases == 3) {
    put_i16(m, SUNSPEC_M_PPV, v_avg * SQRT3, SUNSPEC_SF_V);
    put_i16(m, SUNSPEC_M_PPV_AB, v[0] * SQRT3, SUNSPEC_SF_V);
    put_i16(m, SUNSPEC_M_PPV_BC, v[1] * SQRT3, SUNSPEC_SF_V);
    put_i16(m, SUNSPEC_M_PPV_CA, v[2] * SQRT3, SUNSPEC_SF_V);
  }
  m[SUNSPEC_M_V_SF] = (uint16_t)(int16_t)SUNSPEC_SF_V;

  // P1/DSMR has no frequency reading; report the nominal grid frequency.
  put_i16(m, SUNSPEC_M_HZ, 50.0, SUNSPEC_SF_HZ);
  m[SUNSPEC_M_HZ_SF] = (uint16_t)(int16_t)SUNSPEC_SF_HZ;

  put_i16(m, SUNSPEC_M_W, w, SUNSPEC_SF_W);
  put_i16(m, SUNSPEC_M_WPHA, w_ph, SUNSPEC_SF_W);
  put_i16(m, SUNSPEC_M_WPHB, phases == 3 ? w_ph : 0, SUNSPEC_SF_W);
  put_i16(m, SUNSPEC_M_WPHC, phases == 3 ? w_ph : 0, SUNSPEC_SF_W);
  m[SUNSPEC_M_W_SF] = (uint16_t)(int16_t)SUNSPEC_SF_W;

  double va = w < 0 ? -w : w;
  put_i16(m, SUNSPEC_M_VA, va, SUNSPEC_SF_VA);
  m[SUNSPEC_M_VA_SF] = (uint16_t)(int16_t)SUNSPEC_SF_VA;

  put_i16(m, SUNSPEC_M_VAR, 0, SUNSPEC_SF_VAR);
  m[SUNSPEC_M_VAR_SF] = (uint16_t)(int16_t)SUNSPEC_SF_VAR;

  double pf = va > 0.5 ? w / va : 1.0;
  put_i16(m, SUNSPEC_M_PF, pf, SUNSPEC_SF_PF);
  m[SUNSPEC_M_PF_SF] = (uint16_t)(int16_t)SUNSPEC_SF_PF;

  put_u32(m, SUNSPEC_M_TOTWHEXP, reading->energy_export_kwh * 1000.0);
  put_u32(m, SUNSPEC_M_TOTWHIMP, reading->energy_import_kwh * 1000.0);
  m[SUNSPEC_M_TOTWH_SF] = (uint16_t)(int16_t)SUNSPEC_SF_TOTWH;

  put_u32(m, SUNSPEC_M_TOTVAHEXP, reading->energy_export_kwh * 1000.0);
  put_u32(m, SUNSPEC_M_TOTVAHIMP, reading->energy_import_kwh * 1000.0);
  m[SUNSPEC_M_TOTVAH_SF] = 0;
  m[SUNSPEC_M_TOTVARH_SF] = 0;

  m[SUNSPEC_M_EVT] = 0;
  m[SUNSPEC_M_EVT + 1] = 0;

  // End marker.
  regs[SUNSPEC_METER_END] = 0xFFFF;
  regs[SUNSPEC_METER_END + 1] = 0;
}
