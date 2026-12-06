#include "boot_button.h"

#include "app_config.h"
#include "led.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sdkconfig.h"

#define BUTTON_GPIO CONFIG_BUTTON_GPIO
#define LONG_PRESS_MS 3000
#define POLL_MS 20

#define UI_NAMESPACE "ui"
#define KEY_CONFIG "config"
#define KEY_PAIR "pair"

static const char *TAG = APP_LOG_TAG;

static bool s_config_mode = false;
static bool s_pair_request = false;

static uint8_t ui_nvs_get_u8(const char *key, uint8_t fallback) {
  nvs_handle_t handle;
  uint8_t value = fallback;
  if (nvs_open(UI_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
    nvs_get_u8(handle, key, &value);
    nvs_close(handle);
  }
  return value;
}

static void ui_nvs_set_u8(const char *key, uint8_t value) {
  nvs_handle_t handle;
  if (nvs_open(UI_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
    nvs_set_u8(handle, key, value);
    nvs_commit(handle);
    nvs_close(handle);
  }
}

static void button_task(void *arg) {
  (void)arg;

  bool pressed_prev = false;
  bool long_fired = false;
  int64_t press_start_ms = 0;

  while (1) {
    bool pressed = gpio_get_level(BUTTON_GPIO) == 0;
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (pressed && !pressed_prev) {
      press_start_ms = now_ms;
      long_fired = false;
    }

    if (pressed && !long_fired && (now_ms - press_start_ms) >= LONG_PRESS_MS) {
      long_fired = true;
      // Immediate feedback while the user keeps holding the button.
      led_status_set_color("button.pair", LED_PRIO_CRITICAL, 160, 0, 255,
                           LED_PATTERN_BREATHE, 1200);
      ESP_LOGI(TAG, "Long press: pairing mode on release");
    }

    if (!pressed && pressed_prev) {
      // Only reboot after release: holding GPIO0 through a reset would put the
      // chip into serial-download mode.
      if (long_fired) {
        ui_nvs_set_u8(KEY_PAIR, 1);
        ui_nvs_set_u8(KEY_CONFIG, 0);
        ESP_LOGI(TAG, "Rebooting into ESP-NOW pairing mode");
      } else {
        uint8_t next = s_config_mode ? 0 : 1;
        ui_nvs_set_u8(KEY_CONFIG, next);
        ESP_LOGI(TAG, "Rebooting into %s mode",
                 next ? "Wi-Fi" : "ESP-NOW link");
      }
      vTaskDelay(pdMS_TO_TICKS(100));
      esp_restart();
    }

    pressed_prev = pressed;
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
  }
}

void boot_button_init(void) {
  s_config_mode = ui_nvs_get_u8(KEY_CONFIG, 0) != 0;
  s_pair_request = ui_nvs_get_u8(KEY_PAIR, 0) != 0;
  if (s_pair_request) {
    // One-shot request.
    ui_nvs_set_u8(KEY_PAIR, 0);
  }

  gpio_config_t config = {
      .pin_bit_mask = 1ULL << BUTTON_GPIO,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  esp_err_t err = gpio_config(&config);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to configure button GPIO %d: %s", BUTTON_GPIO,
             esp_err_to_name(err));
    return;
  }

  if (xTaskCreate(button_task, "button", 3072, NULL, 5, NULL) != pdPASS) {
    ESP_LOGE(TAG, "Failed to start button task");
  }
}

bool boot_button_config_mode(void) { return s_config_mode; }

bool boot_button_take_pair_request(void) {
  bool requested = s_pair_request;
  s_pair_request = false;
  return requested;
}
