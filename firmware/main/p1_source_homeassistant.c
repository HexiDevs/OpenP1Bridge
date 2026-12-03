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
// entities or non-numeric states.
static bool fetch_state(const char *base, const char *token, const char *entity,
                        double *out) {
  if (!entity || !entity[0]) {
    return false;
  }
  char url[320];
  build_url(url, sizeof(url), base, entity);

  cJSON *json = p1_http_get_json(url, token);
  if (!json) {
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
    }
  }
  cJSON_Delete(json);
  return ok;
}

static void homeassistant_task(void *arg) {
  (void)arg;
  const char *base = settings_get_string("p1Host", "");
  const char *token = settings_get_string("p1Token", "");
  const char *power = settings_get_string("p1PowerEntity", "");
  const char *gas = settings_get_string("p1GasEntity", "");
  const char *import = settings_get_string("p1EnergyImportEntity", "");
  const char *export = settings_get_string("p1EnergyExportEntity", "");

  while (1) {
    p1_reading_t r = {0};
    double v = 0;
    bool any = false;

    if (fetch_state(base, token, power, &v)) {
      r.power_w = v;
      any = true;
    }
    if (fetch_state(base, token, gas, &v)) {
      r.gas_m3 = v;
      any = true;
    }
    if (fetch_state(base, token, import, &v)) {
      r.energy_import_kwh = v;
      any = true;
    }
    if (fetch_state(base, token, export, &v)) {
      r.energy_export_kwh = v;
      any = true;
    }

    if (any) {
      r.valid = true;
      if (s_sink) {
        s_sink(&r);
      }
    } else {
      ESP_LOGW(TAG, "Home Assistant poll returned no usable entities");
    }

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
