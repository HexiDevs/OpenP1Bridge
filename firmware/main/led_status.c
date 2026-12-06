#include "led_status.h"

#include <string.h>

#include "app_config.h"
#include "app_mode.h"
#include "espnow_link.h"
#include "led.h"
#include "p1.h"
#include "wifi.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define LED_STATUS_POLL_MS 200

// Standard LED language, used by both Wi-Fi and ESP-NOW modes:
//   green solid      healthy / data flowing
//   blue blink       searching / connecting (no peer, Wi-Fi connecting)
//   purple breathe   pairing window
//   yellow blink     paired/connected, waiting for P1 data
//   orange breathe   stale data or transmit failure
//   amber blink      Wi-Fi access point / fallback
//   red blink        fatal/init error
//   cyan fast blink  OTA upload
//   green double     pairing succeeded (transient, 3 s)
// There is no white boot state; the LED stays off until a real state exists.
#define COLOR_GREEN 0, 255, 0
#define COLOR_BLUE 0, 80, 255
#define COLOR_AMBER 255, 120, 0
#define COLOR_YELLOW 255, 200, 0
#define COLOR_ORANGE 255, 60, 0
#define COLOR_PURPLE 160, 0, 255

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
    app_mode_t mode = app_mode_get();
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (mode == APP_MODE_ESPNOW) {
      espnow_status_t link = espnow_link_get_status();

      if (link.pairing) {
        // Pairing window: purple breathe.
        apply("espnow.pairing", LED_PRIO_CRITICAL, COLOR_PURPLE,
              LED_PATTERN_BREATHE, 1200);
      } else if (!link.paired) {
        apply("espnow.nopeer", LED_PRIO_NETWORK, COLOR_BLUE,
              LED_PATTERN_BLINK, 500);
      } else if (link.role == ESPNOW_ROLE_METER) {
        p1_reading_t p1 = p1_get_reading();
        if (!p1.valid) {
          apply("espnow.tx.wait", LED_PRIO_P1, COLOR_YELLOW,
                LED_PATTERN_BLINK, 1000);
        } else if (p1.last_update_ms > 0 &&
                   (now_ms - p1.last_update_ms) > CONFIG_LED_P1_STALE_MS) {
          apply("espnow.tx.stale", LED_PRIO_P1, COLOR_ORANGE,
                LED_PATTERN_BREATHE, 1500);
        } else if (link.last_tx_ok) {
          apply("espnow.tx.ok", LED_PRIO_P1, COLOR_GREEN,
                LED_PATTERN_SOLID, 0);
        } else {
          apply("espnow.tx.fail", LED_PRIO_P1, COLOR_ORANGE,
                LED_PATTERN_BREATHE, 1500);
        }
      } else {
        p1_reading_t p1 = p1_get_reading();
        if (!p1.valid) {
          apply("espnow.rx.wait", LED_PRIO_P1, COLOR_YELLOW,
                LED_PATTERN_BLINK, 1000);
        } else if (p1.last_update_ms > 0 &&
                   (now_ms - p1.last_update_ms) > CONFIG_LED_P1_STALE_MS) {
          apply("espnow.rx.stale", LED_PRIO_P1, COLOR_ORANGE,
                LED_PATTERN_BREATHE, 1500);
        } else {
          apply("espnow.rx.ok", LED_PRIO_P1, COLOR_GREEN,
                LED_PATTERN_SOLID, 0);
        }
      }
    } else {
      wifi_status_t wifi = wifi_get_status();
      p1_reading_t p1 = p1_get_reading();

      if (wifi.ap_mode) {
        // Fallback/configured access point: reachable, but not on the network.
        apply("wifi.ap", LED_PRIO_NETWORK, COLOR_AMBER, LED_PATTERN_BLINK,
              1000);
      } else if (!wifi.connected) {
        apply("wifi.connecting", LED_PRIO_NETWORK, COLOR_BLUE,
              LED_PATTERN_BLINK, 500);
      } else if (!p1.valid) {
        // Network is up, but the meter has not produced a reading yet.
        apply("p1.waiting", LED_PRIO_P1, COLOR_YELLOW, LED_PATTERN_BLINK,
              1000);
      } else if (p1.last_update_ms > 0 &&
                 (now_ms - p1.last_update_ms) > CONFIG_LED_P1_STALE_MS) {
        // Readings have stopped arriving: data is stale.
        apply("p1.stale", LED_PRIO_P1, COLOR_ORANGE, LED_PATTERN_BREATHE,
              1500);
      } else {
        // Everything is healthy.
        apply("p1.ok", LED_PRIO_P1, COLOR_GREEN, LED_PATTERN_SOLID, 0);
      }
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
