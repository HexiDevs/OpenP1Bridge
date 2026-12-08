#include "mqtt.h"

#include <string.h>

// Setter registry. Adding a published value is one new file in setters/ plus
// one row here; nothing else in the firmware needs to change.

extern const mqtt_setter_t *mqtt_setter_status(void);
extern const mqtt_setter_t *mqtt_setter_power(void);
extern const mqtt_setter_t *mqtt_setter_energy_import(void);
extern const mqtt_setter_t *mqtt_setter_energy_export(void);
extern const mqtt_setter_t *mqtt_setter_gas(void);
extern const mqtt_setter_t *mqtt_setter_activated(void);

static const mqtt_setter_t *(*const k_setters[])(void) = {
    mqtt_setter_status,
    mqtt_setter_power,
    mqtt_setter_energy_import,
    mqtt_setter_energy_export,
    mqtt_setter_gas,
    mqtt_setter_activated,
};

static const int k_setter_count = sizeof(k_setters) / sizeof(k_setters[0]);

int mqtt_setter_count(void) { return k_setter_count; }

const mqtt_setter_t *mqtt_setter_at(int index) {
  if (index < 0 || index >= k_setter_count) {
    return NULL;
  }
  return k_setters[index]();
}

const mqtt_setter_t *mqtt_setter_by_id(const char *id) {
  if (!id) {
    return NULL;
  }
  for (int i = 0; i < k_setter_count; i++) {
    const mqtt_setter_t *setter = k_setters[i]();
    if (setter && setter->id && strcmp(setter->id, id) == 0) {
      return setter;
    }
  }
  return NULL;
}
