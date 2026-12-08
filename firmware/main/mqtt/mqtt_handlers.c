#include "mqtt.h"

#include <string.h>

// Handler registry. Adding a subscribed command is one new file in handlers/
// plus one row here; nothing else in the firmware needs to change.

extern const mqtt_handler_t *mqtt_handler_activated(void);

static const mqtt_handler_t *(*const k_handlers[])(void) = {
    mqtt_handler_activated,
};

static const int k_handler_count = sizeof(k_handlers) / sizeof(k_handlers[0]);

int mqtt_handler_count(void) { return k_handler_count; }

const mqtt_handler_t *mqtt_handler_at(int index) {
  if (index < 0 || index >= k_handler_count) {
    return NULL;
  }
  return k_handlers[index]();
}
