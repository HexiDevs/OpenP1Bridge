#include "p1_source.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "p1_http.h"
#include "settings.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Home Assistant source.
//
// Reads sensor states from the HA REST API:
//   GET <p1Host>/api/states/<entity_id>   with an "Authorization: Bearer" token.
// `p1Host` is the base URL including scheme and port, e.g.
// "http://homeassistant.local:8123". Each configured entity maps to a field.

#define P1_POLL_INTERVAL_MS 2000

static const char *TAG = APP_LOG_TAG;

static p1_sink_fn s_sink;
static TaskHandle_t s_task;

static void build_url(char *out, size_t len, const char *base, const char *entity) {
  if (strncmp(base, "http://", 7) == 0 || strncmp(base, "https://", 8) == 0) {
    snprintf(out, len, "%s/api/states/%s", base, entity);
  } else {
    snprintf(out, len, "http://%s/api/states/%s", base, entity);
  }
}

// Fetch one entity's numeric state. Returns false for missing/unavailable
// entities or non-numeric states. `verbose` logs the reason for a failure; the
// caller only sets it on the first failing poll to avoid log spam.
static bool fetch_state(const char *base, const char *token, const char *entity,
                        double *out, bool verbose) {
  if (!entity || !entity[0]) {
    return false;
  }
  char url[320];
  build_url(url, sizeof(url), base, entity);

  cJSON *json = p1_http_get_json(url, token);
  if (!json) {
    if (verbose) {
      // p1_http_get_json already logs a non-200 status; reaching here without
      // one means the request never completed (DNS, connect, or TLS).
      ESP_LOGW(TAG, "%s: no response from %s", entity, url);
    }
    return false;
  }

  bool ok = false;
  const cJSON *state = cJSON_GetObjectItemCaseSensitive(json, "state");
  if (cJSON_IsString(state) && state->valuestring) {
    char *end = NULL;
    double v = strtod(state->valuestring, &end);
    if (end != state->valuestring) {
      *out = v;
      ok = true;
    } else if (verbose) {
      ESP_LOGW(TAG, "%s: state is not numeric (\"%s\")", entity,
               state->valuestring);
    }
  } else if (verbose) {
    ESP_LOGW(TAG, "%s: response has no \"state\" field", entity);
  }
  cJSON_Delete(json);
  return ok;
}

// Number of non-empty entity ids configured for a field.
static int field_count(const cJSON *field) {
  if (!cJSON_IsArray(field)) {
    return 0;
  }
  int count = 0;
  const cJSON *item = NULL;
  cJSON_ArrayForEach(item, field) {
    if (cJSON_IsString(item) && item->valuestring && item->valuestring[0]) {
      count++;
    }
  }
  return count;
}

// Sum one field across every configured entity (e.g. normal + daluren). Returns
// true when at least one entity produced a numeric state.
static bool fetch_field(const cJSON *field, const char *base, const char *token,
                        double *out, bool verbose) {
  if (!cJSON_IsArray(field)) {
    return false;
  }

  double sum = 0;
  bool any = false;
  const cJSON *item = NULL;
  cJSON_ArrayForEach(item, field) {
    if (!cJSON_IsString(item) || !item->valuestring || !item->valuestring[0]) {
      continue;
    }
    double value = 0;
    if (fetch_state(base, token, item->valuestring, &value, verbose)) {
      sum += value;
      any = true;
    }
  }

  if (any) {
    *out = sum;
  }
  return any;
}

static void homeassistant_task(void *arg) {
  (void)arg;
  const char *base = settings_get_string("p1Host", "");
  const char *token = settings_get_string("p1Token", "");
  const cJSON *active = settings_get_active();

  // Borrowed references into the active settings, stable for the task's life.
  const cJSON *fields[4] = {
      cJSON_GetObjectItemCaseSensitive(active, "p1PowerEntity"),
      cJSON_GetObjectItemCaseSensitive(active, "p1GasEntity"),
      cJSON_GetObjectItemCaseSensitive(active, "p1EnergyImportEntity"),
      cJSON_GetObjectItemCaseSensitive(active, "p1EnergyExportEntity"),
  };
  const char *names[4] = {"power", "gas", "import", "export"};

  ESP_LOGI(TAG, "Home Assistant source: host=%s token=%s", base,
           token[0] ? "set" : "MISSING");
  for (int i = 0; i < 4; i++) {
    ESP_LOGI(TAG, "%s-entities: %d configured", names[i],
             field_count(fields[i]));
  }

  // Per-entity failure reasons are logged once at the start of a failure
  // episode (until every configured entity succeeds again), so a persistent
  // problem does not spam the log every 2 s.
  bool failing = false;

  while (1) {
    p1_reading_t r = {0};
    double *const out[4] = {&r.power_w, &r.gas_m3, &r.energy_import_kwh,
                            &r.energy_export_kwh};
    bool any = false;
    int fails = 0;
    bool verbose = !failing;

    for (int i = 0; i < 4; i++) {
      if (field_count(fields[i]) == 0) {
        continue;
      }
      if (fetch_field(fields[i], base, token, out[i], verbose)) {
        any = true;
      } else {
        fails++;
      }
    }

    if (any) {
      r.valid = true;
      if (s_sink) {
        s_sink(&r);
      }
    } else if (fails > 0 && !failing) {
      ESP_LOGW(TAG, "Home Assistant poll returned no usable entities (host=%s)",
               base);
    }

    failing = fails > 0;

    vTaskDelay(pdMS_TO_TICKS(P1_POLL_INTERVAL_MS));
  }
}

static bool homeassistant_start(const cJSON *cfg, p1_sink_fn sink) {
  (void)cfg;
  s_sink = sink;
  const char *base = settings_get_string("p1Host", "");
  if (!base[0]) {
    ESP_LOGE(TAG, "Home Assistant source needs p1Host");
    return false;
  }
  xTaskCreate(homeassistant_task, "p1_homeassistant", 4096, NULL, 4, &s_task);
  return true;
}

static void homeassistant_stop(void) {
  if (s_task) {
    vTaskDelete(s_task);
    s_task = NULL;
  }
}

static const p1_source_t k_homeassistant = {
    .id = "homeassistant",
    .label = "Home Assistant",
    .start = homeassistant_start,
    .stop = homeassistant_stop,
};

const p1_source_t *p1_source_homeassistant(void) { return &k_homeassistant; }
