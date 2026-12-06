#include "p1_source.h"

#include "app_config.h"
#include "espnow_link.h"

#include "esp_log.h"

// Inverter-node P1 source: readings arrive over the ESP-NOW long-range link
// from the meter node and are pushed into the normal P1 manager.

static const char *TAG = APP_LOG_TAG;

static bool espnow_start(const cJSON *cfg, p1_sink_fn sink) {
  (void)cfg;

  if (!espnow_link_is_active()) {
    ESP_LOGE(TAG, "ESP-NOW link is not active");
    return false;
  }

  espnow_link_set_p1_sink(sink);
  ESP_LOGI(TAG, "P1 source: ESP-NOW receiver");
  return true;
}

static void espnow_stop(void) { espnow_link_set_p1_sink(NULL); }

static const p1_source_t k_espnow = {
    .id = "espnow",
    .label = "ESP-NOW (meter node)",
    .start = espnow_start,
    .stop = espnow_stop,
};

const p1_source_t *p1_source_espnow(void) { return &k_espnow; }
