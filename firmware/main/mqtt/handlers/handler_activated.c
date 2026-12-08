#include "mqtt.h"

#include <stdbool.h>

#include "text_util.h"

// `<base>/activated` — command topic. Payload `true`/`false` (also accepts
// `1`/`0` and `on`/`off`) enables or disables the bridge. The resulting state
// is echoed on `<base>/activated/state` and in the `status` payload.

static void on_activated(const char *payload, int len) {
  bool activated = false;
  if (text_parse_bool(payload, (size_t)len, &activated)) {
    mqtt_set_activated(activated);
  }
}

static const mqtt_handler_t k_activated = {
    .suffix = "activated",
    .on_message = on_activated,
};

const mqtt_handler_t *mqtt_handler_activated(void) { return &k_activated; }
