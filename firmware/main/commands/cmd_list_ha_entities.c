#include "commands.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "app_config.h"
#include "cJSON.h"
#include "jsonrpc.h"
#include "p1_http.h"
#include "settings.h"
#include "websocket.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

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

// Upper bound on how many sensors we return, so a huge HA install cannot
// exhaust memory or produce an unusably large WebSocket frame.
#define HA_MAX_ENTITIES 400

// True when a sensor belongs to the requested field. `kind` is one of
// "power"/"energy"/"gas"; empty/"any" matches everything. Mirrors the web UI's
// client-side filter so each picker only gets its plausible sensors.
static bool sensor_matches(const char *kind, const char *unit,
                           const char *device_class) {
  if (!kind || !kind[0] || strcmp(kind, "any") == 0) {
    return true;
  }
  const char *u = unit ? unit : "";
  const char *d = device_class ? device_class : "";

  if (strcmp(kind, "power") == 0) {
    return strcasecmp(d, "power") == 0 || strcasecmp(u, "W") == 0 ||
           strcasecmp(u, "kW") == 0;
  }
  if (strcmp(kind, "energy") == 0) {
    return strcasecmp(d, "energy") == 0 || strcasecmp(u, "kWh") == 0 ||
           strcasecmp(u, "Wh") == 0 || strcasecmp(u, "MWh") == 0;
  }
  if (strcmp(kind, "gas") == 0) {
    return strcasecmp(d, "gas") == 0 || strcmp(u, "m³") == 0 ||
           strcasecmp(u, "m3") == 0;
  }
  return true;
}

// Append one parsed HA state object to `arr` when it is a matching sensor.
static void add_sensor(cJSON *arr, const char *json, const char *kind) {
  if (cJSON_GetArraySize(arr) >= HA_MAX_ENTITIES) {
    return;
  }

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

  if (!sensor_matches(kind, unit, device_class)) {
    cJSON_Delete(obj);
    return;
  }

  cJSON *entry = cJSON_CreateObject();
  if (!entry) {
    cJSON_Delete(obj);
    return;
  }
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
  const char *kind; // borrowed filter, e.g. "power"/"energy"/"gas"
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
        add_sensor(s->entities, s->buf, s->kind);
      }
      s->capturing = false;
      s->len = 0;
    }
  }

  return true;
}

// Everything the worker task needs to send the reply once the (potentially
// slow) Home Assistant fetch is done.
typedef struct {
  int fd;
  int id;
  bool has_id;
  char kind[16]; // optional filter: "power"/"energy"/"gas" ("" = all)
} ha_job_t;

// Build and send the JSON-RPC reply from the worker task, then clean up.
static void job_reply(const ha_job_t *job, cJSON *result) {
  if (job->has_id) {
    cJSON *resp = jsonrpc_result_new(job->id, result);
    esp_err_t err = websocket_send_json(job->fd, resp);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "Failed to send HA entity reply: %s", esp_err_to_name(err));
    }
    cJSON_Delete(resp);
  } else {
    cJSON_Delete(result);
  }
}

// Worker task: fetch HA's states and reply. Runs off the HTTP/WebSocket server
// task so a slow or unreachable HA cannot block the web UI (which would make
// the request appear to never get a reply).
static void ha_job_task(void *arg) {
  ha_job_t *job = (ha_job_t *)arg;

  // Copy the settings so a concurrent set_settings cannot invalidate the
  // pointers while this task is running.
  bool using_pending = false;
  char host[320];
  char token[512];
  snprintf(host, sizeof(host), "%s", effective_string("p1Host", &using_pending));
  snprintf(token, sizeof(token), "%s",
           effective_string("p1Token", &using_pending));

  cJSON *result = cJSON_CreateObject();
  cJSON *entities = result ? cJSON_AddArrayToObject(result, "entities") : NULL;
  if (!result || !entities) {
    cJSON_Delete(result);
    if (job->has_id) {
      cJSON *resp =
          jsonrpc_error_new(job->id, JSONRPC_INTERNAL_ERROR, "out of memory");
      websocket_send_json(job->fd, resp);
      cJSON_Delete(resp);
    }
    free(job);
    vTaskDelete(NULL);
    return;
  }
  cJSON_AddBoolToObject(result, "using_pending", using_pending);

  if (!host[0]) {
    cJSON_AddStringToObject(result, "error", "no_host");
    job_reply(job, result);
    free(job);
    vTaskDelete(NULL);
    return;
  }
  if (!token[0]) {
    cJSON_AddStringToObject(result, "error", "no_token");
    job_reply(job, result);
    free(job);
    vTaskDelete(NULL);
    return;
  }

  // Same scheme fallback as the Home Assistant P1 source.
  char url[352];
  if (strncmp(host, "http://", 7) == 0 || strncmp(host, "https://", 8) == 0) {
    snprintf(url, sizeof(url), "%s/api/states", host);
  } else {
    snprintf(url, sizeof(url), "http://%s/api/states", host);
  }

  ESP_LOGI(TAG, "Fetching HA entity list from %s", url);

  ha_scan_t *scan = calloc(1, sizeof(ha_scan_t));
  if (!scan) {
    cJSON_AddStringToObject(result, "error", "oom");
    job_reply(job, result);
    free(job);
    vTaskDelete(NULL);
    return;
  }
  scan->entities = entities;
  scan->kind = job->kind;

  bool ok = p1_http_get_stream(url, token, scan_chunk, scan);
  free(scan);
  if (!ok) {
    ESP_LOGW(TAG, "HA entity list fetch failed for %s", url);
    cJSON_AddStringToObject(result, "error", "unreachable");
  } else {
    ESP_LOGI(TAG, "HA entity list: %d sensor(s) (kind=%s)",
             cJSON_GetArraySize(entities), job->kind[0] ? job->kind : "all");
  }

  job_reply(job, result);
  free(job);
  vTaskDelete(NULL);
}

void cmd_list_ha_entities(command_ctx_t *ctx) {
  ha_job_t *job = malloc(sizeof(*job));
  if (!job) {
    cmd_error(ctx, JSONRPC_INTERNAL_ERROR, "out of memory");
    return;
  }
  job->fd = ctx->fd;
  job->id = ctx->has_id ? ctx->id : JSONRPC_NO_ID;
  job->has_id = ctx->has_id;
  job->kind[0] = '\0';

  // Optional filter so each entity picker gets only its plausible sensors.
  const cJSON *kind =
      cJSON_IsObject(ctx->params)
          ? cJSON_GetObjectItemCaseSensitive(ctx->params, "kind")
          : NULL;
  if (cJSON_IsString(kind) && kind->valuestring) {
    snprintf(job->kind, sizeof(job->kind), "%s", kind->valuestring);
  }

  if (xTaskCreate(ha_job_task, "ha_entities", 6144, job, 4, NULL) != pdPASS) {
    free(job);
    cmd_error(ctx, JSONRPC_INTERNAL_ERROR, "failed to start worker");
    return;
  }

  // The worker sends the reply; the dispatcher must not send one.
  ctx->deferred = true;
}
