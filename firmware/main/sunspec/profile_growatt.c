#include "sunspec.h"

#include <string.h>

// Growatt profile: a Growatt hybrid inverter does not read SunSpec. It polls an
// Eastron SDM630 (or compatible) three-phase meter over Modbus RTU at 9600 8N1,
// address 2, using FC4 input registers with 32-bit big-endian floats (high word
// first). The register addresses below are Modbus PDU addresses following the
// SDM630 protocol document. Adjust this table if a specific inverter polls a
// different subset.

#define GROWATT_REGS 346

static uint16_t s_regs[GROWATT_REGS];

static void put_f32(uint16_t *regs, uint16_t off, double value) {
  float f = (float)value;
  uint32_t u;
  memcpy(&u, &f, sizeof(u));
  regs[off] = (uint16_t)(u >> 16);
  regs[off + 1] = (uint16_t)(u & 0xFFFF);
}

static void growatt_refresh(const p1_reading_t *r) {
  memset(s_regs, 0, sizeof(s_regs));

  double v[3] = {r->voltage_v, r->voltage_l2_v, r->voltage_l3_v};
  double a[3] = {r->current_a, r->current_l2_a, r->current_l3_a};
  double w = r->power_w;

  int phases = (v[1] > 1.0 || v[2] > 1.0 || a[1] > 0.01 || a[2] > 0.01) ? 3 : 1;
  double w_ph = w / phases;
  double v_avg = phases == 3 ? (v[0] + v[1] + v[2]) / 3.0 : v[0];
  double a_tot = phases == 3 ? a[0] + a[1] + a[2] : a[0];
  const double SQRT3 = 1.7320508075688772;

  // Per phase: voltage, current, active/apparent/reactive power, power factor.
  for (int p = 0; p < 3; p++) {
    put_f32(s_regs, (uint16_t)(0 + p * 2), v[p]);
    put_f32(s_regs, (uint16_t)(6 + p * 2), a[p]);
    put_f32(s_regs, (uint16_t)(12 + p * 2), p < phases ? w_ph : 0.0);
    put_f32(s_regs, (uint16_t)(18 + p * 2), v[p] * a[p]);
    put_f32(s_regs, (uint16_t)(24 + p * 2), 0.0);
    put_f32(s_regs, (uint16_t)(30 + p * 2), 0.99);
  }

  put_f32(s_regs, 42, v_avg);                          // average L-N voltage
  put_f32(s_regs, 46, phases == 3 ? a_tot / 3.0 : a_tot); // average L-N current
  put_f32(s_regs, 48, a_tot);                          // total line current
  put_f32(s_regs, 52, w);                              // total active power
  put_f32(s_regs, 56, w < 0 ? -w : w);                 // total apparent power
  put_f32(s_regs, 60, 0.0);                            // total reactive power
  put_f32(s_regs, 62, 0.99);                           // total power factor
  put_f32(s_regs, 70, 50.0);                           // frequency
  put_f32(s_regs, 72, r->energy_import_kwh);           // imported energy kWh
  put_f32(s_regs, 74, r->energy_export_kwh);           // exported energy kWh
  put_f32(s_regs, 76, 0.0);                            // imported reactive kWh
  put_f32(s_regs, 78, 0.0);                            // exported reactive kWh
  put_f32(s_regs, 80,
          r->energy_import_kwh + r->energy_export_kwh); // total apparent kWh

  put_f32(s_regs, 200, v[0] * SQRT3);                  // L1-L2 voltage
  put_f32(s_regs, 202, v[1] * SQRT3);                  // L2-L3 voltage
  put_f32(s_regs, 204, v[2] * SQRT3);                  // L3-L1 voltage

  put_f32(s_regs, 342,
          r->energy_import_kwh + r->energy_export_kwh); // total active energy
}

static bool growatt_start(const cJSON *cfg) {
  (void)cfg;
  p1_reading_t zero = {0};
  growatt_refresh(&zero);
  return true;
}

static void growatt_on_reading(const p1_reading_t *r) { growatt_refresh(r); }

static const uint16_t *growatt_map(uint16_t *base, uint16_t *count) {
  *base = 0;
  *count = GROWATT_REGS;
  return s_regs;
}

static const meter_profile_t k_growatt = {
    .id = "growatt",
    .label = "Growatt (SDM630 meter)",
    .protocol = "Modbus (SDM630)",
    .start = growatt_start,
    .stop = NULL,
    .on_reading = growatt_on_reading,
    .map = growatt_map,
};

const meter_profile_t *profile_growatt(void) { return &k_growatt; }
