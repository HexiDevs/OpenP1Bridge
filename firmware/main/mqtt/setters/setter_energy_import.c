#include "mqtt.h"

#include <stdio.h>

#include "p1.h"

// `<base>/energy_import` — cumulative import in kWh.

static int format_energy_import(char *buf, size_t len,
                                const mqtt_value_t *value) {
  return snprintf(buf, len, "%.3f", value->number);
}

static bool read_energy_import(mqtt_value_t *out) {
  p1_reading_t r = p1_get_reading();
  if (!r.valid) {
    return false;
  }
  out->kind = MQTT_VALUE_DOUBLE;
  out->number = r.energy_import_kwh;
  return true;
}

static const mqtt_setter_t k_energy_import = {
    .id = "energy_import",
    .suffix = "energy_import",
    .format = format_energy_import,
    .read = read_energy_import,
    .ha_component = "sensor",
    .ha_name = "Energie import",
    .unit = "kWh",
    .device_class = "energy",
    .state_class = "total_increasing",
};

const mqtt_setter_t *mqtt_setter_energy_import(void) { return &k_energy_import; }
