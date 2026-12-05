#include "led_status.h"

#include <string.h>

#include "app_config.h"
#include "led.h"
#include "p1.h"
#include "wifi.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define LED_STATUS_POLL_MS 200

// Default palette. The global `ledBrightness` setting scales all of these.
#define COLOR_GREEN 0, 255, 0
#define COLOR_BLUE 0, 80, 255
#define COLOR_AMBER 255, 120, 0
#define COLOR_YELLOW 255, 200, 0
#define COLOR_ORANGE 255, 60, 0

static const char *TAG = APP_LOG_TAG;

// The id of the health status currently published by this task. Ids are string
// literals, so keeping the pointer is safe.
static const char *s_current_id = NULL;

static void apply(const char *id, led_priority_t prio, uint8_t r, uint8_t g,
                  uint8_t b, led_pattern_t pattern, uint16_t period_ms) {
  if (s_current_id && strcmp(s_current_id, id) == 0) {
    return;
  }
  if (s_current_id) {
    led_status_clear(s_current_id);
  }
  led_status_set_color(id, prio, r, g, b, pattern, period_ms);
  s_current_id = id;
}

static void led_status_task(void *arg) {
  (void)arg;

  while (1) {
    wifi_status_t wifi = wifi_get_status();
    p1_reading_t p1 = p1_get_reading();
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (wifi.ap_mode) {
      // Fallback/configured access point: reachable, but not on the network.
      apply("wifi.ap", LED_PRIO_NETWORK, COLOR_AMBER, LED_PATTERN_BLINK,
            1000);
    } else if (!wifi.connected) {
      apply("wifi.connecting", LED_PRIO_NETWORK, COLOR_BLUE,
            LED_PATTERN_BLINK, 500);
    } else if (!p1.valid) {
      // Network is up, but the meter has not produced a reading yet.
      apply("p1.waiting", LED_PRIO_P1, COLOR_YELLOW, LED_PATTERN_BLINK, 1500);
    } else if (p1.last_update_ms > 0 &&
               (now_ms - p1.last_update_ms) > CONFIG_LED_P1_STALE_MS) {
      // Readings have stopped arriving: data is stale.
      apply("p1.stale", LED_PRIO_P1, COLOR_ORANGE, LED_PATTERN_BREATHE, 1500);
    } else {
      // Everything is healthy.
      apply("p1.ok", LED_PRIO_P1, COLOR_GREEN, LED_PATTERN_SOLID, 0);
    }

    vTaskDelay(pdMS_TO_TICKS(LED_STATUS_POLL_MS));
  }
}

void led_status_start(void) {
  if (xTaskCreate(led_status_task, "led_status", 3072, NULL, 3, NULL) !=
      pdPASS) {
    ESP_LOGE(TAG, "Failed to start LED status task");
  }
}
