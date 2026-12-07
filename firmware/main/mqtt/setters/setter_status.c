#include "mqtt.h"

#include <stdio.h>
#include <string.h>

// `<base>/status` — "running" | "disabled" | "p1Error". Retained so a late
// subscriber (or Home Assistant) always sees the current state.

static int format_status(char *buf, size_t len, const mqtt_value_t *value) {
  (void)value;
  return snprintf(buf, len, "%s", mqtt_state());
}

static bool read_status(mqtt_value_t *out) {
  out->kind = MQTT_VALUE_STRING;
  out->string = mqtt_state();
  return true;
}

static const mqtt_setter_t k_status = {
    .id = "status",
    .suffix = "status",
    .retain = true,
    .format = format_status,
    .read = read_status,
    .ha_component = "sensor",
    .ha_name = "Status",
};

const mqtt_setter_t *mqtt_setter_status(void) { return &k_status; }
