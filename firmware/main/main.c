#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

#define LED_GPIO 48
#define LED_COUNT 1
#define LED_BRIGHTNESS 30 // 0-255
#define RAINBOW_STEP_MS 20
#define LOG_INTERVAL_MS 5000

static const char *TAG = "OpenP1Bridge";

static led_strip_handle_t configure_led(void) {
  led_strip_config_t strip_config = {
      .strip_gpio_num = LED_GPIO,
      .max_leds = LED_COUNT,
      .led_model = LED_MODEL_WS2812,
      .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
  };

  led_strip_rmt_config_t rmt_config = {
      .resolution_hz = 10 * 1000 * 1000, // 10 MHz
  };

  led_strip_handle_t led_strip = NULL;
  ESP_ERROR_CHECK(
      led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));
  ESP_ERROR_CHECK(led_strip_clear(led_strip));
  return led_strip;
}

void app_main(void) {
  ESP_LOGI(TAG, "OpenP1Bridge firmware started");

  led_strip_handle_t led_strip = configure_led();
  uint16_t hue = 0;
  TickType_t last_log = xTaskGetTickCount();

  while (1) {
    ESP_ERROR_CHECK(
        led_strip_set_pixel_hsv(led_strip, 0, hue, 255, LED_BRIGHTNESS));
    ESP_ERROR_CHECK(led_strip_refresh(led_strip));

    TickType_t now = xTaskGetTickCount();
    if ((now - last_log) >= pdMS_TO_TICKS(LOG_INTERVAL_MS)) {
      ESP_LOGI(TAG, "LED HSV: (%u, 255, %u)", hue, LED_BRIGHTNESS);
      last_log = now;
    }

    hue = (hue + 1) % 360;
    vTaskDelay(pdMS_TO_TICKS(RAINBOW_STEP_MS));
  }
}
