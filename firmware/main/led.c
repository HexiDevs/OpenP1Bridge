#include "led.h"

#include "app_config.h"
#include "settings.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "sdkconfig.h"

#define LED_GPIO CONFIG_LED_GPIO
#define LED_COUNT 1
#define LED_BRIGHTNESS_DEFAULT 30 // 0-255
#define RAINBOW_STEP_MS 20
#define LOG_INTERVAL_MS 5000

static const char *TAG = APP_LOG_TAG;

static led_strip_handle_t s_strip = NULL;
static uint8_t s_brightness = LED_BRIGHTNESS_DEFAULT;

static void led_task(void *arg) {
  uint16_t hue = 0;
  TickType_t last_log = xTaskGetTickCount();

  while (1) {
    if (s_strip) {
      led_strip_set_pixel_hsv(s_strip, 0, hue, 255, s_brightness);
      led_strip_refresh(s_strip);
    }

    TickType_t now = xTaskGetTickCount();
    if ((now - last_log) >= pdMS_TO_TICKS(LOG_INTERVAL_MS)) {
      ESP_LOGI(TAG, "LED HSV: (%u, 255, %u)", hue, s_brightness);
      last_log = now;
    }

    hue = (hue + 1) % 360;
    vTaskDelay(pdMS_TO_TICKS(RAINBOW_STEP_MS));
  }
}

void led_init(void) {
  s_brightness =
      (uint8_t)settings_get_int("ledBrightness", LED_BRIGHTNESS_DEFAULT);

  led_strip_config_t strip_config = {
      .strip_gpio_num = LED_GPIO,
      .max_leds = LED_COUNT,
      .led_model = LED_MODEL_WS2812,
      .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
  };

  led_strip_rmt_config_t rmt_config = {
      .resolution_hz = 10 * 1000 * 1000, // 10 MHz
  };

  if (led_strip_new_rmt_device(&strip_config, &rmt_config, &s_strip) ==
      ESP_OK) {
    led_strip_clear(s_strip);
  } else {
    ESP_LOGE(TAG, "Failed to initialize LED strip");
    s_strip = NULL;
  }

  xTaskCreate(led_task, "led", 3072, NULL, 4, NULL);
}

uint8_t led_get_brightness(void) { return s_brightness; }

void led_set_brightness(uint8_t brightness) { s_brightness = brightness; }
