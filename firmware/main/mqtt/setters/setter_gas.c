#include "mqtt.h"

#include <stdio.h>

#include "p1.h"

// `<base>/gas` — cumulative gas meter reading in m³.

static int format_gas(char *buf, size_t len, const mqtt_value_t *value) {
  return snprintf(buf, len, "%.3f", value->number);
}

static bool read_gas(mqtt_value_t *out) {
  p1_reading_t r = p1_get_reading();
  if (!r.valid) {
    return false;
  }
  out->kind = MQTT_VALUE_DOUBLE;
  out->number = r.gas_m3;
  return true;
}

static const mqtt_setter_t k_gas = {
    .id = "gas",
    .suffix = "gas",
    .format = format_gas,
    .read = read_gas,
    .ha_component = "sensor",
    .ha_name = "Gasstand",
    .unit = "m\u00b3",
    .device_class = "gas",
    .state_class = "total_increasing",
};

const mqtt_setter_t *mqtt_setter_gas(void) { return &k_gas; }
