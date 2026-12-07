#include "p1_source.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "p1_http.h"
#include "settings.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// HomeWizard Wi-Fi P1 meter source (API v1 and v2).
//
// The meter advertises which API it speaks at GET /api, e.g.
//   {"product_name":"P1 Meter","api_version":"v1"}
// We probe that once and then poll the matching endpoint:
//
//   v1: GET /api/v1/data          (no auth)
//   v2: POST /api/user            -> {"token": "..."}   (once, cached)
//       GET /api/measurement      (Authorization: <token>, no "Bearer")
//
// Both return a flat JSON object; the field names differ slightly between the
// two versions and are mapped below. The v2 token is refreshed automatically
// when the meter rejects it (e.g. after a factory reset).

#define P1_POLL_INTERVAL_MS 1000
#define P1_RETRY_INTERVAL_MS 2000
#define HW_TOKEN_MAX 128

static const char *TAG = APP_LOG_TAG;

static p1_sink_fn s_sink;
static TaskHandle_t s_task;

typedef enum { HW_API_UNKNOWN = 0, HW_API_V1, HW_API_V2 } hw_api_t;

// Read a numeric field that may be encoded as a JSON number or a numeric
// string.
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

// Build "<base>/<path>", adding an http:// scheme when the host has none.
static void build_url(char *out, size_t len, const char *host,
                      const char *path) {
  if (strncmp(host, "http://", 7) == 0 || strncmp(host, "https://", 8) == 0) {
    snprintf(out, len, "%s%s", host, path);
  } else {
    snprintf(out, len, "http://%s%s", host, path);
  }
}

// Probe GET /api and decide which API version the meter speaks. Returns
// HW_API_UNKNOWN when the meter is not reachable yet (for example before Wi-Fi
// has connected); the caller retries instead of guessing an API version.
static hw_api_t detect_api(const char *host) {
  char url[256];
  build_url(url, sizeof(url), host, "/api");

  cJSON *json = p1_http_get_json(url, NULL);
  if (!json) {
    ESP_LOGW(TAG, "HomeWizard /api probe failed (%s), will retry", url);
    return HW_API_UNKNOWN;
  }

  hw_api_t api = HW_API_V1;
  const cJSON *ver = cJSON_GetObjectItemCaseSensitive(json, "api_version");
  if (cJSON_IsString(ver) && ver->valuestring) {
    if (strncmp(ver->valuestring, "v2", 2) == 0) {
      api = HW_API_V2;
    } else if (strncmp(ver->valuestring, "v1", 2) == 0) {
      api = HW_API_V1;
    }
  }
  ESP_LOGI(TAG, "HomeWizard API version: %s", api == HW_API_V2 ? "v2" : "v1");
  cJSON_Delete(json);
  return api;
}

// Request a fresh v2 API token from the meter. Returns true on success and
// copies the token into `token`.
static bool fetch_token(const char *host, char *token, size_t len) {
  char url[256];
  build_url(url, sizeof(url), host, "/api/user");

  char body[128];
  snprintf(body, sizeof(body), "{\"name\":\"%s\"}", APP_NAME);

  cJSON *json = p1_http_post_json(url, body, NULL);
  if (!json) {
    ESP_LOGW(TAG, "HomeWizard token request failed (%s)", url);
    return false;
  }

  bool ok = false;
  const cJSON *tok = cJSON_GetObjectItemCaseSensitive(json, "token");
  if (cJSON_IsString(tok) && tok->valuestring && tok->valuestring[0]) {
    snprintf(token, len, "%s", tok->valuestring);
    ok = true;
  }
  cJSON_Delete(json);
  return ok;
}

// Map a measurement object to a reading. Handles both v1 and v2 field names.
static void parse_reading(const cJSON *json, p1_reading_t *r) {
  double v = 0;

  // Active power: v1 `active_power_w`, v2 `power_w`.
  if (json_number(json, "power_w", &v) ||
      json_number(json, "active_power_w", &v)) {
    r->power_w = v;
  }
  if (json_number(json, "energy_import_kwh", &v) ||
      json_number(json, "total_power_import_kwh", &v)) {
    r->energy_import_kwh = v;
  }
  if (json_number(json, "energy_export_kwh", &v) ||
      json_number(json, "total_power_export_kwh", &v)) {
    r->energy_export_kwh = v;
  }
  if (json_number(json, "total_gas_m3", &v)) {
    r->gas_m3 = v;
  }
  // Voltage/current: v1 `active_voltage_l1_v`/`active_current_l1_a`,
  // v2 `voltage_l1_v`/`current_l1_a`. L2/L3 follow the same pattern.
  if (json_number(json, "voltage_l1_v", &v) ||
      json_number(json, "active_voltage_l1_v", &v)) {
    r->voltage_v = v;
  }
  if (json_number(json, "voltage_l2_v", &v) ||
      json_number(json, "active_voltage_l2_v", &v)) {
    r->voltage_l2_v = v;
  }
  if (json_number(json, "voltage_l3_v", &v) ||
      json_number(json, "active_voltage_l3_v", &v)) {
    r->voltage_l3_v = v;
  }
  if (json_number(json, "current_l1_a", &v) ||
      json_number(json, "active_current_l1_a", &v)) {
    r->current_a = v;
  }
  if (json_number(json, "current_l2_a", &v) ||
      json_number(json, "active_current_l2_a", &v)) {
    r->current_l2_a = v;
  }
  if (json_number(json, "current_l3_a", &v) ||
      json_number(json, "active_current_l3_a", &v)) {
    r->current_l3_a = v;
  }
  r->valid = true;
}

static void homewizard_task(void *arg) {
  (void)arg;
  const char *host = settings_get_string("p1Host", "");

  hw_api_t api = HW_API_UNKNOWN;
  char url[256] = {0};
  char token[HW_TOKEN_MAX] = {0};

  while (1) {
    if (api == HW_API_UNKNOWN) {
      api = detect_api(host);
      if (api == HW_API_UNKNOWN) {
        vTaskDelay(pdMS_TO_TICKS(P1_RETRY_INTERVAL_MS));
        continue;
      }
      build_url(url, sizeof(url), host,
                api == HW_API_V2 ? "/api/measurement" : "/api/v1/data");
    }

    if (api == HW_API_V2 && !token[0] &&
        !fetch_token(host, token, sizeof(token))) {
      vTaskDelay(pdMS_TO_TICKS(P1_POLL_INTERVAL_MS));
      continue;
    }

    cJSON *json = p1_http_get_json_auth(url, token);
    if (!json) {
      if (api == HW_API_V2) {
        // The token may have been invalidated; drop it so the next iteration
        // requests a new one.
        ESP_LOGW(TAG, "HomeWizard poll failed (%s), refreshing token", url);
        token[0] = '\0';
      } else {
        ESP_LOGW(TAG, "HomeWizard poll failed (%s)", url);
      }
      // Back off a little so a meter that is resetting connections is not
      // hammered with a new one every second.
      vTaskDelay(pdMS_TO_TICKS(P1_RETRY_INTERVAL_MS));
      continue;
    }

    p1_reading_t r = {0};
    parse_reading(json, &r);
    if (s_sink) {
      s_sink(&r);
    }
    cJSON_Delete(json);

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
