#include "commands.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "jsonrpc.h"
#include "p1_http.h"
#include "settings.h"

#include "esp_log.h"

static const char *TAG = APP_LOG_TAG;

// `list_ha_entities` — return the Home Assistant sensors the web UI can pick
// from when configuring the P1 entity fields.
//
// The device (not the browser) talks to HA, because the browser cannot reach it
// cross-origin and must not hold the token. The base URL and token are taken
// from the pending settings when present (so a just-edited value works before a
// restart), otherwise from the active settings; `using_pending` tells the UI to
// warn about that.
//
// HA's /api/states returns every entity at once, which can be far larger than
// the device's memory. It is streamed and scanned one top-level object at a
// time, keeping only `sensor.*` entries.

// Effective string: the pending value when the key is staged, else the active
// value. `pending_used` is set when the pending value was used, even if it is
// empty (the webapp stages an empty secret to clear it).
static const char *effective_string(const char *key, bool *pending_used) {
  const cJSON *pending = settings_get_pending();
  const cJSON *item =
      pending ? cJSON_GetObjectItemCaseSensitive(pending, key) : NULL;
  if (item) {
    if (pending_used) {
      *pending_used = true;
    }
    return (cJSON_IsString(item) && item->valuestring) ? item->valuestring : "";
  }
  return settings_get_string(key, "");
}

// Append one parsed HA state object to `arr` if it is a sensor.
static void add_sensor(cJSON *arr, const char *json) {
  cJSON *obj = cJSON_Parse(json);
  if (!obj) {
    return;
  }

  const cJSON *eid = cJSON_GetObjectItemCaseSensitive(obj, "entity_id");
  if (!cJSON_IsString(eid) || !eid->valuestring ||
      strncmp(eid->valuestring, "sensor.", 7) != 0) {
    cJSON_Delete(obj);
    return;
  }

  const char *name = NULL;
  const char *unit = NULL;
  const char *device_class = NULL;
  const cJSON *attrs = cJSON_GetObjectItemCaseSensitive(obj, "attributes");
  if (cJSON_IsObject(attrs)) {
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(attrs, "friendly_name");
    if (cJSON_IsString(n)) {
      name = n->valuestring;
    }
    const cJSON *u =
        cJSON_GetObjectItemCaseSensitive(attrs, "unit_of_measurement");
    if (cJSON_IsString(u)) {
      unit = u->valuestring;
    }
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(attrs, "device_class");
    if (cJSON_IsString(d)) {
      device_class = d->valuestring;
    }
  }

  cJSON *entry = cJSON_CreateObject();
  cJSON_AddStringToObject(entry, "entity_id", eid->valuestring);
  cJSON_AddStringToObject(entry, "name", name ? name : eid->valuestring);
  cJSON_AddStringToObject(entry, "unit", unit ? unit : "");
  cJSON_AddStringToObject(entry, "device_class", device_class ? device_class : "");
  cJSON_AddItemToArray(arr, entry);
  cJSON_Delete(obj);
}

// Incremental scanner state. `buf` holds the current top-level object; objects
// larger than the buffer are skipped instead of overflowing.
#define HA_OBJ_BUF 4096

typedef struct {
  cJSON *entities;
  int depth;
  bool in_string;
  bool escape;
  bool capturing;
  bool overflow;
  size_t len;
  char buf[HA_OBJ_BUF];
} ha_scan_t;

static bool scan_chunk(const char *data, int len, void *user) {
  ha_scan_t *s = user;

  for (int i = 0; i < len; i++) {
    char c = data[i];

    // Inside a string: copy through, honour escapes, and just watch for the
    // closing quote. Braces here are literal characters.
    if (s->in_string) {
      if (s->capturing && !s->overflow) {
        if (s->len < HA_OBJ_BUF - 1) {
          s->buf[s->len++] = c;
        } else {
          s->overflow = true;
        }
      }
      if (s->escape) {
        s->escape = false;
      } else if (c == '\\') {
        s->escape = true;
      } else if (c == '"') {
        s->in_string = false;
      }
      continue;
    }

    if (c == '"') {
      s->in_string = true;
    } else if (c == '{') {
      if (s->depth == 0) {
        // First brace of a top-level array element: start a fresh capture.
        s->capturing = true;
        s->overflow = false;
        s->len = 0;
      }
      s->depth++;
    } else if (c == '}') {
      if (s->depth > 0) {
        s->depth--;
      }
    }

    // Copy the character (and nested braces) into the capture buffer.
    if (s->capturing && !s->overflow) {
      if (s->len < HA_OBJ_BUF - 1) {
        s->buf[s->len++] = c;
      } else {
        s->overflow = true;
      }
    }

    // The matching brace closes the top-level object: parse just that one.
    if (c == '}' && s->depth == 0 && s->capturing) {
      if (!s->overflow) {
        s->buf[s->len] = '\0';
        add_sensor(s->entities, s->buf);
      }
      s->capturing = false;
      s->len = 0;
    }
  }

  return true;
}

void cmd_list_ha_entities(command_ctx_t *ctx) {
  (void)ctx->params;

  bool using_pending = false;
  const char *host = effective_string("p1Host", &using_pending);
  const char *token = effective_string("p1Token", &using_pending);

  cJSON *result = cJSON_CreateObject();
  cJSON_AddBoolToObject(result, "using_pending", using_pending);
  cJSON *entities = cJSON_AddArrayToObject(result, "entities");

  if (!host[0]) {
    cJSON_AddStringToObject(result, "error", "no_host");
    cmd_result(ctx, result);
    return;
  }
  if (!token[0]) {
    cJSON_AddStringToObject(result, "error", "no_token");
    cmd_result(ctx, result);
    return;
  }

  // Same scheme fallback as the Home Assistant P1 source.
  char url[320];
  if (strncmp(host, "http://", 7) == 0 || strncmp(host, "https://", 8) == 0) {
    snprintf(url, sizeof(url), "%s/api/states", host);
  } else {
    snprintf(url, sizeof(url), "http://%s/api/states", host);
  }

  ha_scan_t *scan = calloc(1, sizeof(ha_scan_t));
  if (!scan) {
    cJSON_AddStringToObject(result, "error", "oom");
    cmd_result(ctx, result);
    return;
  }
  scan->entities = entities;

  bool ok = p1_http_get_stream(url, token, scan_chunk, scan);
  free(scan);
  if (!ok) {
    ESP_LOGW(TAG, "HA entity list fetch failed for %s", url);
    cJSON_AddStringToObject(result, "error", "unreachable");
  }

  cmd_result(ctx, result);
}
