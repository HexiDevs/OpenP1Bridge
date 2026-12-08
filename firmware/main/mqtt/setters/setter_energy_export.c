#include "mqtt.h"

#include <stdio.h>

#include "p1.h"

// `<base>/energy_export` — cumulative export in kWh.

static int format_energy_export(char *buf, size_t len,
                                const mqtt_value_t *value) {
  return snprintf(buf, len, "%.3f", value->number);
}

static bool read_energy_export(mqtt_value_t *out) {
  p1_reading_t r = p1_get_reading();
  if (!r.valid) {
    return false;
  }
  out->kind = MQTT_VALUE_DOUBLE;
  out->number = r.energy_export_kwh;
  return true;
}

static const mqtt_setter_t k_energy_export = {
    .id = "energy_export",
    .suffix = "energy_export",
    .format = format_energy_export,
    .read = read_energy_export,
    .ha_component = "sensor",
    .ha_name = "Energie export",
    .unit = "kWh",
    .device_class = "energy",
    .state_class = "total_increasing",
};

const mqtt_setter_t *mqtt_setter_energy_export(void) { return &k_energy_export; }
