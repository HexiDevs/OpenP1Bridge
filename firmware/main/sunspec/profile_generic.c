#include "sunspec.h"
#include "sunspec_model.h"

// Generic SunSpec AC meter (Model 1 + Model 201/203). Useful for inverters that
// accept a standard SunSpec meter without vendor-specific handling; it differs
// from the SolarEdge profile only in identity today, which is exactly the point
// of one file per type.

static uint16_t s_regs[SUNSPEC_TOTAL_REGS];

static bool generic_start(const cJSON *cfg) {
  (void)cfg;
  p1_reading_t zero = {0};
  sunspec_meter_build(s_regs, &zero);
  return true;
}

static void generic_on_reading(const p1_reading_t *reading) {
  sunspec_meter_build(s_regs, reading);
}

static const uint16_t *generic_map(uint16_t *base, uint16_t *count) {
  *base = 0;
  *count = SUNSPEC_TOTAL_REGS;
  return s_regs;
}

static const meter_profile_t k_generic = {
    .id = "generic",
    .label = "Generiek SunSpec (201/203)",
    .protocol = "SunSpec",
    .start = generic_start,
    .stop = NULL,
    .on_reading = generic_on_reading,
    .map = generic_map,
};

const meter_profile_t *profile_generic(void) { return &k_generic; }
