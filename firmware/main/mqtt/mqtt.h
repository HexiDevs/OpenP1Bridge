#pragma once

#include <stdbool.h>

#include "mqtt_types.h"

// MQTT bridge
// -----------
// A two-way link to an MQTT broker, independent of the P1 source plugins (the
// `esphome` source keeps its own client; the two may share a broker):
//
//   - outbound: registered *setters* publish the bridge status, power and meter
//     values on `<base>/<suffix>`, with optional Home Assistant discovery.
//   - inbound:  registered *handlers* receive `<base>/<suffix>`; `activated`
//     enables/disables the bridge.
//
// Configuration comes from the active settings: `mqttEnabled`, `mqttBroker`,
// `mqttUsername`, `mqttPassword`, `mqttBaseTopic`, `mqttHomeAssistant`.

// Snapshot of the MQTT link, embedded in the `status` payload.
typedef struct {
  bool enabled;   // mqttEnabled setting
  bool connected; // broker connection is up
  bool activated; // bridge activation (from MQTT or the web UI)
  char broker[128];
  char base_topic[64];
  char state[16];      // "running" | "disabled" | "p1Error"
  char last_error[64]; // last connection error, empty when none
} mqtt_status_t;

// Start the client if MQTT is enabled and a broker is configured. Otherwise a
// no-op, so the bridge runs normally without MQTT. Call once, after Wi-Fi.
void mqtt_start(void);

// Bridge activation. Defaults to true; set from the `activated` MQTT topic or
// the `set_activated` command. Publishes the new state immediately.
bool mqtt_is_activated(void);
void mqtt_set_activated(bool activated);

// Publish a registered setter's value now (push). No-op when unknown or when
// the link is down.
void mqtt_set_double(const char *id, double value);
void mqtt_set_bool(const char *id, bool value);
void mqtt_set_str(const char *id, const char *value);

// Publish an arbitrary payload on `<base>/<suffix>`.
void mqtt_publish_raw(const char *suffix, const char *payload, bool retain);

// Publish an arbitrary payload on an absolute topic (not base-prefixed), e.g.
// the Home Assistant discovery topics.
void mqtt_publish_topic(const char *topic, const char *payload, bool retain);

// Current bridge state string ("running"/"disabled"/"p1Error").
const char *mqtt_state(void);

mqtt_status_t mqtt_get_status(void);

// Registry access (mirrors p1_source_count/at).
int mqtt_setter_count(void);
const mqtt_setter_t *mqtt_setter_at(int index);
const mqtt_setter_t *mqtt_setter_by_id(const char *id);
int mqtt_handler_count(void);
const mqtt_handler_t *mqtt_handler_at(int index);
