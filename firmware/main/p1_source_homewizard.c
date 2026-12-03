#include "p1_source.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "p1_http.h"
#include "settings.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// HomeWizard Wi-Fi P1 meter source.
//
// Polls the meter's local REST API: GET http://<host>/api/v1/data. The response
// is a flat JSON object with fields such as `active_power_w`,
// `total_power_import_kwh`, `total_power_export_kwh`, `total_gas_m3`,
// `active_voltage_l1_v` and `active_current_l1_a`.

#define P1_POLL_INTERVAL_MS 1000

static const char *TAG = APP_LOG_TAG;

static p1_sink_fn s_sink;
static TaskHandle_t s_task;

// Read a numeric field that may be encoded as a JSON number or a numeric string.
static bool json_number(const cJSON *obj, const char *key, double *out) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
  if (!item) {
    return false;
  }
  if (cJSON_IsNumber(item)) {
    *out = item->valuedouble;
    return true;
  }
  if (cJSON_IsString(item) && item->valuestring) {
    char *end = NULL;
    double v = strtod(item->valuestring, &end);
    if (end != item->valuestring) {
      *out = v;
      return true;
    }
  }
  return false;
}

static void build_url(char *out, size_t len, const char *host) {
  if (strncmp(host, "http://", 7) == 0 || strncmp(host, "https://", 8) == 0) {
    snprintf(out, len, "%s/api/v1/data", host);
  } else {
    snprintf(out, len, "http://%s/api/v1/data", host);
  }
}

static void homewizard_task(void *arg) {
  (void)arg;
  const char *host = settings_get_string("p1Host", "");
  char url[256];
  build_url(url, sizeof(url), host);

  while (1) {
    cJSON *json = p1_http_get_json(url, NULL);
    if (json) {
      p1_reading_t r = {0};
      double v = 0;
      if (json_number(json, "active_power_w", &v)) {
        r.power_w = v;
      }
      if (json_number(json, "total_power_import_kwh", &v)) {
        r.energy_import_kwh = v;
      }
      if (json_number(json, "total_power_export_kwh", &v)) {
        r.energy_export_kwh = v;
      }
      if (json_number(json, "total_gas_m3", &v)) {
        r.gas_m3 = v;
      }
      if (json_number(json, "active_voltage_l1_v", &v)) {
        r.voltage_v = v;
      }
      if (json_number(json, "active_current_l1_a", &v)) {
        r.current_a = v;
      }
      r.valid = true;
      if (s_sink) {
        s_sink(&r);
      }
      cJSON_Delete(json);
    } else {
      ESP_LOGW(TAG, "HomeWizard poll failed (%s)", url);
    }

    vTaskDelay(pdMS_TO_TICKS(P1_POLL_INTERVAL_MS));
  }
}

static bool homewizard_start(const cJSON *cfg, p1_sink_fn sink) {
  (void)cfg;
  s_sink = sink;
  const char *host = settings_get_string("p1Host", "");
  if (!host[0]) {
    ESP_LOGE(TAG, "HomeWizard source needs p1Host");
    return false;
  }
  xTaskCreate(homewizard_task, "p1_homewizard", 4096, NULL, 4, &s_task);
  return true;
}

static void homewizard_stop(void) {
  if (s_task) {
    vTaskDelete(s_task);
    s_task = NULL;
  }
}

static const p1_source_t k_homewizard = {
    .id = "homewizard",
    .label = "HomeWizard P1 (lokaal)",
    .start = homewizard_start,
    .stop = homewizard_stop,
};

const p1_source_t *p1_source_homewizard(void) { return &k_homewizard; }
