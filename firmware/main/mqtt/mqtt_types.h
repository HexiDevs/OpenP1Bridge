#pragma once

#include <stdbool.h>
#include <stddef.h>

// MQTT extension points
// ---------------------
// The MQTT bridge is built from two small, self-contained registries so adding a
// new value or command is one new file plus one registry row (mirroring the P1
// source plugins in p1.c):
//
//   - a *setter* publishes one value to one topic and, optionally, declares the
//     Home Assistant discovery metadata for it. The core owns the topic, the
//     payload format and the discovery message, so the setter only has to know
//     how to turn a value into a payload.
//   - a *handler* reacts to one subscribed topic. The core prefixes the
//     configured base topic and matches the incoming topic by exact suffix.

typedef enum {
  MQTT_VALUE_DOUBLE,
  MQTT_VALUE_BOOL,
  MQTT_VALUE_STRING,
} mqtt_value_kind_t;

// A typed value passed to a setter's formatter.
typedef struct {
  mqtt_value_kind_t kind;
  double number;
  bool boolean;
  const char *string; // borrowed; not owned by the core
} mqtt_value_t;

// One publishable value. Adding a metric = one file in setters/ + one row in
// mqtt_setters.c.
typedef struct mqtt_setter {
  const char *id;     // logical name used in code, e.g. "power"
  const char *suffix; // topic suffix under the base topic, e.g. "power"
  bool retain;        // publish with the MQTT retain flag
  // Format `value` into `buf` (raw scalar, HA-friendly). May be NULL to use the
  // core's default formatting.
  int (*format)(char *buf, size_t len, const mqtt_value_t *value);
  // Optional periodic poll: fill `out` and return true to publish the value.
  // Lets a setter stay in sync without any caller pushing it. Setters without a
  // `read` are push-only (driven by mqtt_set_*()).
  bool (*read)(mqtt_value_t *out);
  // Optional Home Assistant discovery metadata. `ha_component` NULL disables
  // discovery for this setter. `ha_command_suffix`/`payload_on`/`payload_off`
  // are only used for commandable entities (e.g. "switch").
  const char *ha_component;      // "sensor" | "switch" | "binary_sensor" | ...
  const char *ha_name;           // friendly name shown in Home Assistant
  const char *unit;              // "W", "kWh", "m3", ...
  const char *device_class;      // "power", "energy", "gas", ...
  const char *state_class;       // "measurement", "total_increasing", ...
  const char *ha_command_suffix; // command topic suffix (switch only)
  const char *payload_on;        // switch: payload that turns it on
  const char *payload_off;       // switch: payload that turns it off
} mqtt_setter_t;

// One subscribed topic. Adding a command = one file in handlers/ + one row in
// mqtt_handlers.c.
typedef struct mqtt_handler {
  const char *suffix; // subscribed topic suffix under the base topic
  void (*on_message)(const char *payload, int len);
} mqtt_handler_t;
