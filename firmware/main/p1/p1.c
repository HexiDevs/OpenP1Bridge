#include "p1.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "jsonrpc.h"
#include "settings.h"
#include "websocket.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = APP_LOG_TAG;

// Plugin registry. Adding a source is one new file plus one row here; nothing
// else in the firmware or webapp needs to change.
extern const p1_source_t *p1_source_local(void);
extern const p1_source_t *p1_source_esphome(void);
extern const p1_source_t *p1_source_homewizard(void);
extern const p1_source_t *p1_source_homeassistant(void);
extern const p1_source_t *p1_source_espnow(void);
extern const p1_source_t *p1_source_auto(void);

static const p1_source_t *(*const k_plugins[])(void) = {
    p1_source_local,
    p1_source_esphome,
    p1_source_homewizard,
    p1_source_homeassistant,
    p1_source_espnow,
    p1_source_auto,
};

static const int k_plugin_count = sizeof(k_plugins) / sizeof(k_plugins[0]);

static p1_reading_t s_reading;
static SemaphoreHandle_t s_lock;
static const p1_source_t *s_active;
static bool s_enabled = true;

// Rolling history kept on the device so the dashboard can render trends without
// the webapp having to accumulate them. Power covers the last 20 s (one sample
// per push tick, ~1 s); gas covers the last 10 min (one sample every 30 s).
#define P1_POWER_HISTORY 20
#define P1_GAS_HISTORY 20
#define P1_GAS_SAMPLE_MS 30000

typedef struct {
  int64_t t_ms; // esp_timer timestamp (ms since boot)
  double value;
} p1_sample_t;

static p1_sample_t s_power_hist[P1_POWER_HISTORY];
static int s_power_count; // number of valid entries (<= P1_POWER_HISTORY)
static int s_power_head;  // index of the oldest entry

static p1_sample_t s_gas_hist[P1_GAS_HISTORY];
static int s_gas_count;
static int s_gas_head;
static int64_t s_last_gas_sample_ms;

// Append to a ring buffer, dropping the oldest entry when full.
static void ring_push(p1_sample_t *buf, int cap, int *count, int *head,
                      int64_t t_ms, double value) {
  if (*count < cap) {
    int idx = (*head + *count) % cap;
    buf[idx].t_ms = t_ms;
    buf[idx].value = value;
    (*count)++;
  } else {
    buf[*head].t_ms = t_ms;
    buf[*head].value = value;
    *head = (*head + 1) % cap;
  }
}

// Serialise a ring buffer as a JSON array of [t_ms, value] pairs (oldest
// first). When `relative` is true, values are emitted as a delta from the
// oldest sample so a slowly rising meter (gas) starts near zero.
static cJSON *ring_to_json(const p1_sample_t *buf, int cap, int count, int head,
                           bool relative) {
  cJSON *arr = cJSON_CreateArray();
  double base = 0;
  if (relative && count > 0) {
    base = buf[head].value;
  }
  for (int i = 0; i < count; i++) {
    const p1_sample_t *s = &buf[(head + i) % cap];
    cJSON *pair = cJSON_CreateArray();
    cJSON_AddItemToArray(pair, cJSON_CreateNumber((double)s->t_ms));
    cJSON_AddItemToArray(pair, cJSON_CreateNumber(s->value - base));
    cJSON_AddItemToArray(arr, pair);
  }
  return arr;
}

int p1_source_count(void) { return k_plugin_count; }

const p1_source_t *p1_source_at(int index) {
  if (index < 0 || index >= k_plugin_count) {
    return NULL;
  }
  return k_plugins[index]();
}

const p1_source_t *p1_source_by_id(const char *id) {
  if (!id) {
    return NULL;
  }
  for (int i = 0; i < k_plugin_count; i++) {
    const p1_source_t *src = k_plugins[i]();
    if (src && src->id && strcmp(src->id, id) == 0) {
      return src;
    }
  }
  return NULL;
}

// Called by the active plugin whenever it has a fresh reading.
static void p1_on_reading(const p1_reading_t *reading) {
  if (!reading) {
    return;
  }
  if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    s_reading = *reading;
    s_reading.last_update_ms = esp_timer_get_time() / 1000;
    xSemaphoreGive(s_lock);
  }
}

p1_reading_t p1_get_reading(void) {
  p1_reading_t copy = {0};
  if (!s_lock) {
    return copy;
  }
  if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    copy = s_reading;
    xSemaphoreGive(s_lock);
  }
  return copy;
}

cJSON *p1_snapshot_json(void) {
  p1_reading_t r = p1_get_reading();

  cJSON *o = cJSON_CreateObject();
  cJSON_AddBoolToObject(o, "valid", r.valid);
  cJSON_AddNumberToObject(o, "power_w", r.power_w);
  cJSON_AddNumberToObject(o, "energy_import_kwh", r.energy_import_kwh);
  cJSON_AddNumberToObject(o, "energy_export_kwh", r.energy_export_kwh);
  cJSON_AddNumberToObject(o, "gas_m3", r.gas_m3);
  // Per-phase voltages/currents (L1..L3).
  cJSON_AddNumberToObject(o, "voltage_l1_v", r.voltage_v);
  cJSON_AddNumberToObject(o, "voltage_l2_v", r.voltage_l2_v);
  cJSON_AddNumberToObject(o, "voltage_l3_v", r.voltage_l3_v);
  cJSON_AddNumberToObject(o, "current_l1_a", r.current_a);
  cJSON_AddNumberToObject(o, "current_l2_a", r.current_l2_a);
  cJSON_AddNumberToObject(o, "current_l3_a", r.current_l3_a);
  cJSON_AddNumberToObject(o, "last_update_ms", (double)r.last_update_ms);
  // Prefer the actual origin reported by a composite source. Plain plugins
  // leave it empty, in which case the active plugin is the source.
  const char *source = r.source[0] ? r.source
                                   : (s_active && s_active->id ? s_active->id
                                                               : "");
  cJSON_AddStringToObject(o, "source", source);

  // Device-side trend buffers: power over the last ~20 s, gas (relative to the
  // start of the window) over the last ~10 min. Each entry is [t_ms, value].
  if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    cJSON_AddItemToObject(o, "power_history",
                          ring_to_json(s_power_hist, P1_POWER_HISTORY,
                                       s_power_count, s_power_head, false));
    cJSON_AddItemToObject(o, "gas_history",
                          ring_to_json(s_gas_hist, P1_GAS_HISTORY, s_gas_count,
                                       s_gas_head, true));
    xSemaphoreGive(s_lock);
  }
  return o;
}

void p1_stop_source(void) {
  if (s_active && s_active->stop) {
    s_active->stop();
  }
  s_active = NULL;

  if (s_lock && xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    memset(&s_reading, 0, sizeof(s_reading));
    s_power_count = 0;
    s_power_head = 0;
    s_gas_count = 0;
    s_gas_head = 0;
    s_last_gas_sample_ms = 0;
    xSemaphoreGive(s_lock);
  }
}

void p1_start_source(const char *id) {
  if (!s_lock) {
    s_lock = xSemaphoreCreateMutex();
  }
  if (!id || id[0] == '\0') {
    id = "local";
  }

  // Stop any previous source before switching.
  if (s_active && s_active->stop) {
    s_active->stop();
  }
  s_active = NULL;

  if (s_lock && xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    memset(&s_reading, 0, sizeof(s_reading));
    xSemaphoreGive(s_lock);
  }

  // Migrate the old two-value setting.
  if (strcmp(id, "onboard") == 0) {
    id = "local";
  } else if (strcmp(id, "external") == 0) {
    id = "esphome";
  }

  const p1_source_t *src = p1_source_by_id(id);
  if (!src) {
    ESP_LOGW(TAG, "Unknown P1 source '%s', falling back to 'local'", id);
    src = p1_source_by_id("local");
  }
  if (!src) {
    ESP_LOGE(TAG, "No P1 source plugins registered");
    return;
  }

  s_active = src;
  if (src->start && !src->start(settings_get_active(), p1_on_reading)) {
    ESP_LOGE(TAG, "Failed to start P1 source '%s'", src->id);
    s_active = NULL;
    return;
  }

  ESP_LOGI(TAG, "P1 source: %s", src->label ? src->label : src->id);
}

void p1_init_source(const char *id) {
  if (!s_lock) {
    s_lock = xSemaphoreCreateMutex();
  }
  s_enabled = true;
  memset(&s_reading, 0, sizeof(s_reading));
  s_power_count = 0;
  s_power_head = 0;
  s_gas_count = 0;
  s_gas_head = 0;
  s_last_gas_sample_ms = 0;

  p1_start_source(id);
}

bool p1_is_enabled(void) { return s_enabled; }

void p1_set_enabled(bool enabled) {
  if (!s_lock || s_enabled == enabled) {
    return;
  }
  s_enabled = enabled;
  if (enabled) {
    p1_start_source("auto");
  } else {
    p1_stop_source();
    ESP_LOGI(TAG, "P1 polling stopped (bridge disabled)");
  }
}

void p1_init(void) {
  p1_init_source(settings_get_string("p1Source", "local"));
}

static void p1_push_task(void *arg) {
  (void)arg;
  int tick = 0;
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (!s_enabled) {
      continue;
    }
    p1_reading_t r = p1_get_reading();
    if (r.valid) {
      int64_t now_ms = esp_timer_get_time() / 1000;
      if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
        ring_push(s_power_hist, P1_POWER_HISTORY, &s_power_count, &s_power_head,
                  now_ms, r.power_w);
        if (s_last_gas_sample_ms == 0 ||
            now_ms - s_last_gas_sample_ms >= P1_GAS_SAMPLE_MS) {
          s_last_gas_sample_ms = now_ms;
          ring_push(s_gas_hist, P1_GAS_HISTORY, &s_gas_count, &s_gas_head,
                    now_ms, r.gas_m3);
        }
        xSemaphoreGive(s_lock);
      }
      cJSON *snap = p1_snapshot_json();
      if (tick++ % 10 == 0) {
        ESP_LOGI(TAG, "P1 phases: L1 %.1fV/%.2fA L2 %.1fV/%.2fA L3 %.1fV/%.2fA",
                 r.voltage_v, r.current_a, r.voltage_l2_v, r.current_l2_a,
                 r.voltage_l3_v, r.current_l3_a);
      }
      websocket_broadcast_event("p1", snap);
    }
  }
}

void p1_push_start(void) {
  xTaskCreate(p1_push_task, "p1_push", 4096, NULL, 4, NULL);
}
