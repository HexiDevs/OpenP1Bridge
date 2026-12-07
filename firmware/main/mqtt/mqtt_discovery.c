#include "mqtt.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "settings.h"

#include "cJSON.h"

// Home Assistant MQTT discovery
// -----------------------------
// Every setter that declares `ha_component` gets a retained discovery message
// on `homeassistant/<component>/<node>/<object>/config`, derived entirely from
// the setter metadata. Adding a metric to setters/ therefore adds its HA entity
// automatically; no extra bookkeeping here.

// Lowercase, non-alphanumeric runs collapsed to '_'. Used for the discovery
// node/object ids so they are stable and valid MQTT topics.
static void slugify(const char *in, char *out, size_t len) {
  size_t n = 0;
  bool last_underscore = false;
  for (const char *p = in; *p && n < len - 1; p++) {
    unsigned char c = (unsigned char)*p;
    if (isalnum(c)) {
      out[n++] = (char)tolower(c);
      last_underscore = false;
    } else if (!last_underscore && n > 0) {
      out[n++] = '_';
      last_underscore = true;
    }
  }
  // Trim a trailing underscore.
  while (n > 0 && out[n - 1] == '_') {
    n--;
  }
  out[n] = '\0';
}

static void publish_setter_discovery(const mqtt_setter_t *setter,
                                     const char *base_topic, const char *node,
                                     const char *device_name) {
  if (!setter->ha_component) {
    return;
  }

  char object[48];
  slugify(setter->suffix, object, sizeof(object));

  char topic[160];
  snprintf(topic, sizeof(topic), "homeassistant/%s/%s/%s/config",
           setter->ha_component, node, object);

  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "name",
                          setter->ha_name ? setter->ha_name : setter->id);

  char unique[96];
  snprintf(unique, sizeof(unique), "%s_%s", node, object);
  cJSON_AddStringToObject(root, "unique_id", unique);

  char state_topic[160];
  snprintf(state_topic, sizeof(state_topic), "%s/%s", base_topic,
           setter->suffix);
  cJSON_AddStringToObject(root, "state_topic", state_topic);

  if (setter->unit) {
    cJSON_AddStringToObject(root, "unit_of_measurement", setter->unit);
  }
  if (setter->device_class) {
    cJSON_AddStringToObject(root, "device_class", setter->device_class);
  }
  if (setter->state_class) {
    cJSON_AddStringToObject(root, "state_class", setter->state_class);
  }
  if (setter->ha_command_suffix) {
    char command_topic[160];
    snprintf(command_topic, sizeof(command_topic), "%s/%s", base_topic,
             setter->ha_command_suffix);
    cJSON_AddStringToObject(root, "command_topic", command_topic);
    cJSON_AddStringToObject(root, "payload_on",
                            setter->payload_on ? setter->payload_on : "true");
    cJSON_AddStringToObject(root, "payload_off",
                            setter->payload_off ? setter->payload_off : "false");
    cJSON_AddStringToObject(root, "state_on",
                            setter->payload_on ? setter->payload_on : "true");
    cJSON_AddStringToObject(root, "state_off",
                            setter->payload_off ? setter->payload_off : "false");
  }

  cJSON *device = cJSON_AddObjectToObject(root, "device");
  cJSON *identifiers = cJSON_AddArrayToObject(device, "identifiers");
  cJSON_AddItemToArray(identifiers, cJSON_CreateString(node));
  cJSON_AddStringToObject(device, "name", device_name);
  cJSON_AddStringToObject(device, "manufacturer", "OpenP1Bridge");
  cJSON_AddStringToObject(device, "model", "OpenP1Bridge");
  cJSON_AddStringToObject(device, "sw_version", APP_VERSION);

  char *payload = cJSON_PrintUnformatted(root);
  if (payload) {
    mqtt_publish_topic(topic, payload, true);
    cJSON_free(payload);
  }
  cJSON_Delete(root);
}

void mqtt_discovery_publish(const char *base_topic) {
  const char *name = settings_get_string("name", APP_NAME);
  char node[48];
  slugify(name, node, sizeof(node));
  if (!node[0]) {
    snprintf(node, sizeof(node), "openp1bridge");
  }

  for (int i = 0; i < mqtt_setter_count(); i++) {
    publish_setter_discovery(mqtt_setter_at(i), base_topic, node, name);
  }
}
