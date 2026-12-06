#include "p1.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "espnow_link.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

// Dynamic ESP-NOW P1 source.
//
// Both nodes run the local DSMR input and the ESP-NOW receiver at the same
// time. The node with fresh local P1 data becomes the meter (local data wins
// and is transmitted); the other becomes the inverter and accepts the peer's
// readings. If P1 moves to the other node the roles swap live, without
// re-pairing.

static const char *TAG = APP_LOG_TAG;

static p1_sink_fn s_sink = NULL;
static const p1_source_t *s_local = NULL;
static SemaphoreHandle_t s_lock = NULL;
static p1_reading_t s_local_reading;
static espnow_role_t s_role = ESPNOW_ROLE_NONE;

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void publish_role(espnow_role_t role) {
  bool changed = false;
  if (s_lock) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    changed = (s_role != role);
    s_role = role;
    xSemaphoreGive(s_lock);
  }
  if (changed) {
    ESP_LOGI(TAG, "P1 role: %s", espnow_role_name(role));
  }
  espnow_link_set_role(role);
}

static void local_sink(const p1_reading_t *reading) {
  if (!reading || !s_lock) {
    return;
  }

  p1_reading_t copy = *reading;
  copy.valid = true;
  copy.last_update_ms = now_ms();
  snprintf(copy.source, sizeof(copy.source), "%s",
           (s_local && s_local->id) ? s_local->id : "local");

  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_local_reading = copy;
  xSemaphoreGive(s_lock);

  publish_role(ESPNOW_ROLE_METER);
  if (s_sink) {
    s_sink(&copy);
  }
}

static void remote_sink(const p1_reading_t *reading) {
  if (!reading || !s_lock) {
    return;
  }

  int64_t now = now_ms();
  bool local_fresh = false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  local_fresh =
      s_local_reading.valid && s_local_reading.last_update_ms > 0 &&
      (now - s_local_reading.last_update_ms) <= CONFIG_ESPNOW_ROLE_SWITCH_MS;
  xSemaphoreGive(s_lock);

  if (local_fresh) {
    // This node has its own meter data: keep using it.
    return;
  }

  publish_role(ESPNOW_ROLE_INVERTER);
  if (s_sink) {
    p1_reading_t copy = *reading;
    snprintf(copy.source, sizeof(copy.source), "%s", "espnow");
    s_sink(&copy);
  }
}

static bool auto_start(const cJSON *cfg, p1_sink_fn sink) {
  if (!s_lock) {
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) {
      return false;
    }
  }

  s_sink = sink;
  memset(&s_local_reading, 0, sizeof(s_local_reading));
  s_role = ESPNOW_ROLE_NONE;

  espnow_link_set_p1_sink(remote_sink);
  publish_role(ESPNOW_ROLE_INVERTER);

  // Use the configured P1 source as the "local" input. This lets a Wi-Fi node
  // acquire its meter over HTTP (e.g. HomeWizard) and forward those readings
  // over ESP-NOW to a detached node.
  const char *source_id = settings_get_string("p1Source", "local");
  if (!source_id || source_id[0] == '\0' || strcmp(source_id, "auto") == 0 ||
      strcmp(source_id, "espnow") == 0) {
    source_id = "local";
  }

  s_local = p1_source_by_id(source_id);
  if (!s_local) {
    ESP_LOGW(TAG, "P1 source '%s' unavailable, falling back to local",
             source_id);
    s_local = p1_source_by_id("local");
  }
  if (!s_local || !s_local->start) {
    ESP_LOGE(TAG, "Local P1 source unavailable");
    return false;
  }
  if (!s_local->start(cfg, local_sink)) {
    ESP_LOGW(TAG, "P1 source '%s' failed to start; receive-only mode",
             s_local->id);
  }

  ESP_LOGI(TAG, "Dynamic P1 source active (%s + ESP-NOW)", s_local->id);
  return true;
}

static void auto_stop(void) {
  if (s_local && s_local->stop) {
    s_local->stop();
  }
  s_local = NULL;
  espnow_link_set_p1_sink(NULL);
  s_sink = NULL;
}

static const p1_source_t k_auto = {
    .id = "auto",
    .label = "Automatisch (ESP-NOW)",
    .start = auto_start,
    .stop = auto_stop,
};

const p1_source_t *p1_source_auto(void) { return &k_auto; }
