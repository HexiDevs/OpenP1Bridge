#include "mqtt.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

// `<base>/activated` — command topic. Payload `true`/`false` (also accepts
// `1`/`0` and `on`/`off`) enables or disables the bridge. The resulting state
// is echoed on `<base>/activated/state` and in the `status` payload.

static bool parse_bool(const char *payload, int len, bool *out) {
  if (len <= 0 || len >= 16) {
    return false;
  }
  char buf[16];
  int n = 0;
  for (int i = 0; i < len && n < (int)sizeof(buf) - 1; i++) {
    char c = payload[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      continue;
    }
    buf[n++] = (char)tolower((unsigned char)c);
  }
  buf[n] = '\0';

  if (strcmp(buf, "true") == 0 || strcmp(buf, "1") == 0 ||
      strcmp(buf, "on") == 0) {
    *out = true;
    return true;
  }
  if (strcmp(buf, "false") == 0 || strcmp(buf, "0") == 0 ||
      strcmp(buf, "off") == 0) {
    *out = false;
    return true;
  }
  return false;
}

static void on_activated(const char *payload, int len) {
  bool activated = false;
  if (parse_bool(payload, len, &activated)) {
    mqtt_set_activated(activated);
  }
}

static const mqtt_handler_t k_activated = {
    .suffix = "activated",
    .on_message = on_activated,
};

const mqtt_handler_t *mqtt_handler_activated(void) { return &k_activated; }
