#include "sunspec.h"
#include "sunspec_model.h"

// SolarEdge profile: a SunSpec AC meter (Model 1 + Model 201/203). SolarEdge
// inverters read this as an external energy meter and use the signed W register
// to steer export. The phase model (201 vs 203) follows the `sunspecPhases`
// setting through sunspec_meter_build().

static uint16_t s_regs[SUNSPEC_TOTAL_REGS];

static bool solaredge_start(const cJSON *cfg) {
  (void)cfg;
  p1_reading_t zero = {0};
  sunspec_meter_build(s_regs, &zero);
  return true;
}

static void solaredge_on_reading(const p1_reading_t *reading) {
  sunspec_meter_build(s_regs, reading);
}

static const uint16_t *solaredge_map(uint16_t *base, uint16_t *count) {
  *base = 0;
  *count = SUNSPEC_TOTAL_REGS;
  return s_regs;
}

static const meter_profile_t k_solaredge = {
    .id = "solaredge",
    .label = "SolarEdge (SunSpec meter)",
    .protocol = "SunSpec",
    .start = solaredge_start,
    .stop = NULL,
    .on_reading = solaredge_on_reading,
    .map = solaredge_map,
};

const meter_profile_t *profile_solaredge(void) { return &k_solaredge; }
