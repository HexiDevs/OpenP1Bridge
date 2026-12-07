#include "mqtt.h"

#include <stdio.h>

// `<base>/activated/state` — retained echo of the bridge activation state.
// Home Assistant's discovery for this setter exposes it as a switch whose
// command topic is `<base>/activated` (see handler_activated.c).

static int format_activated(char *buf, size_t len, const mqtt_value_t *value) {
  (void)value;
  return snprintf(buf, len, "%s", mqtt_is_activated() ? "true" : "false");
}

static bool read_activated(mqtt_value_t *out) {
  out->kind = MQTT_VALUE_BOOL;
  out->boolean = mqtt_is_activated();
  return true;
}

static const mqtt_setter_t k_activated = {
    .id = "activated",
    .suffix = "activated/state",
    .retain = true,
    .format = format_activated,
    .read = read_activated,
    .ha_component = "switch",
    .ha_name = "Actief",
    .ha_command_suffix = "activated",
    .payload_on = "true",
    .payload_off = "false",
};

const mqtt_setter_t *mqtt_setter_activated(void) { return &k_activated; }
