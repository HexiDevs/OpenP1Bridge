#include "espnow_forward.h"

#include "app_config.h"
#include "espnow_link.h"
#include "p1.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define FORWARD_POLL_MS 200

static const char *TAG = APP_LOG_TAG;
static bool s_started = false;

static void forward_task(void *arg) {
  (void)arg;

  int64_t last_update_ms = -1;
  int64_t last_send_ms = 0;

  while (1) {
    // Only the meter node transmits. The role can change after pairing, so
    // check it every iteration instead of relying on the detected role.
    espnow_status_t link = espnow_link_get_status();
    if (link.role != ESPNOW_ROLE_METER) {
      vTaskDelay(pdMS_TO_TICKS(FORWARD_POLL_MS));
      continue;
    }

    p1_reading_t reading = p1_get_reading();
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (reading.valid) {
      bool changed = (reading.last_update_ms != last_update_ms);
      bool heartbeat =
          (now_ms - last_send_ms) >= CONFIG_ESPNOW_TX_INTERVAL_MS;
      if (changed || heartbeat) {
        esp_err_t err = espnow_link_send_p1(&reading);
        if (err == ESP_OK) {
          last_update_ms = reading.last_update_ms;
          last_send_ms = now_ms;
        } else if (err != ESP_ERR_INVALID_STATE) {
          ESP_LOGW(TAG, "ESP-NOW send failed: %s", esp_err_to_name(err));
        }
      }
    }

    vTaskDelay(pdMS_TO_TICKS(FORWARD_POLL_MS));
  }
}

void espnow_forward_start(void) {
  if (s_started) {
    return;
  }
  s_started = true;
  if (xTaskCreate(forward_task, "espnow_fwd", 3072, NULL, 4, NULL) != pdPASS) {
    s_started = false;
    ESP_LOGE(TAG, "Failed to start ESP-NOW forwarder");
  }
}
