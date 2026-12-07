#include "mqtt.h"

#include <stdio.h>

#include "p1.h"

// `<base>/power` — signed watts (+ import, − export).

static int format_power(char *buf, size_t len, const mqtt_value_t *value) {
  return snprintf(buf, len, "%.1f", value->number);
}

static bool read_power(mqtt_value_t *out) {
  p1_reading_t r = p1_get_reading();
  if (!r.valid) {
    return false;
  }
  out->kind = MQTT_VALUE_DOUBLE;
  out->number = r.power_w;
  return true;
}

static const mqtt_setter_t k_power = {
    .id = "power",
    .suffix = "power",
    .format = format_power,
    .read = read_power,
    .ha_component = "sensor",
    .ha_name = "Vermogen",
    .unit = "W",
    .device_class = "power",
    .state_class = "measurement",
};

const mqtt_setter_t *mqtt_setter_power(void) { return &k_power; }
