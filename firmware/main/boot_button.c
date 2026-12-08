#include "boot_button.h"

#include "app_config.h"
#include "led.h"
#include "settings.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define BUTTON_GPIO CONFIG_BUTTON_GPIO
#define FACTORY_RESET_HOLD_MS CONFIG_BUTTON_FACTORY_RESET_MS
// Warn at 20%, 50% and 80% of the hold time (2 s, 5 s and 8 s for the default).
#define FACTORY_RESET_WARN_MS (FACTORY_RESET_HOLD_MS / 5)
#define FACTORY_RESET_MID_MS (FACTORY_RESET_HOLD_MS / 2)
#define FACTORY_RESET_URGENT_MS (FACTORY_RESET_HOLD_MS * 4 / 5)
#define RESET_CONFIRM_MS 1000
#define POLL_MS 20

static const char *TAG = APP_LOG_TAG;

static const char *HOLD_STATUS_ID = "button.reset";
static const char *DONE_STATUS_ID = "button.reset.done";

typedef enum {
  RESET_STAGE_IDLE = 0,
  RESET_STAGE_WARN,
  RESET_STAGE_URGENT,
  RESET_STAGE_FAST,
  RESET_STAGE_ARMED,
} reset_stage_t;

static reset_stage_t reset_stage_for_elapsed(int64_t elapsed_ms) {
  if (elapsed_ms >= FACTORY_RESET_HOLD_MS) {
    return RESET_STAGE_ARMED;
  }
  if (elapsed_ms >= FACTORY_RESET_URGENT_MS) {
    return RESET_STAGE_FAST;
  }
  if (elapsed_ms >= FACTORY_RESET_MID_MS) {
    return RESET_STAGE_URGENT;
  }
  if (elapsed_ms >= FACTORY_RESET_WARN_MS) {
    return RESET_STAGE_WARN;
  }
  return RESET_STAGE_IDLE;
}

static void show_reset_stage(reset_stage_t stage) {
  switch (stage) {
  case RESET_STAGE_WARN:
    // Amber blink: the reset is coming, but the user can still let go.
    led_status_set_color(HOLD_STATUS_ID, LED_PRIO_BUTTON, 255, 120, 0,
                         LED_PATTERN_BLINK, 800);
    ESP_LOGI(TAG, "Keep holding BOOT to factory reset");
    break;
  case RESET_STAGE_URGENT:
    // Orange, blinking faster.
    led_status_set_color(HOLD_STATUS_ID, LED_PRIO_BUTTON, 255, 60, 0,
                         LED_PATTERN_BLINK, 500);
    ESP_LOGI(TAG, "Factory reset getting closer");
    break;
  case RESET_STAGE_FAST:
    // Red, blinking faster still.
    led_status_set_color(HOLD_STATUS_ID, LED_PRIO_BUTTON, 255, 0, 0,
                         LED_PATTERN_BLINK, 250);
    ESP_LOGI(TAG, "Factory reset almost armed");
    break;
  case RESET_STAGE_ARMED:
    led_status_set_color(HOLD_STATUS_ID, LED_PRIO_BUTTON, 255, 0, 0,
                         LED_PATTERN_DOUBLE_BLINK, 400);
    ESP_LOGW(TAG, "Factory reset armed; release BOOT to confirm");
    break;
  case RESET_STAGE_IDLE:
  default:
    led_status_clear(HOLD_STATUS_ID);
    break;
  }
}

static void button_task(void *arg) {
  (void)arg;

  // If BOOT is already held when the task starts (for example during power-up),
  // ignore it until it has been released: only a fresh press can start a reset.
  bool pressed_prev = gpio_get_level(BUTTON_GPIO) == 0;
  bool tracking = false;
  reset_stage_t stage = RESET_STAGE_IDLE;
  int64_t press_start_ms = 0;

  while (1) {
    bool pressed = gpio_get_level(BUTTON_GPIO) == 0;
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (pressed && !pressed_prev) {
      // Fresh press. The first 20% of the hold intentionally shows nothing,
      // so the LED does not react instantly to an accidental tap.
      press_start_ms = now_ms;
      stage = RESET_STAGE_IDLE;
      tracking = true;
    }

    if (pressed && tracking) {
      reset_stage_t next = reset_stage_for_elapsed(now_ms - press_start_ms);
      if (next != stage) {
        stage = next;
        show_reset_stage(stage);
      }
    }

    if (!pressed && pressed_prev && tracking) {
      // The reset runs on release, never while the button is held: holding
      // GPIO0 through a reboot would enter serial-download mode. Re-check the
      // elapsed time so a release between polls still sees the armed stage.
      reset_stage_t final = reset_stage_for_elapsed(now_ms - press_start_ms);
      tracking = false;
      stage = RESET_STAGE_IDLE;

      if (final == RESET_STAGE_ARMED) {
        led_status_clear(HOLD_STATUS_ID);
        led_status_set_color(DONE_STATUS_ID, LED_PRIO_BUTTON, 255, 0, 0,
                             LED_PATTERN_SOLID, 0);
        ESP_LOGW(TAG,
                 "Factory reset confirmed; erasing settings and rebooting");
        vTaskDelay(pdMS_TO_TICKS(RESET_CONFIRM_MS));
        settings_erase_all();
        esp_restart();
      } else {
        if (final != RESET_STAGE_IDLE) {
          ESP_LOGI(TAG, "BOOT released before factory reset threshold");
        }
        led_status_clear(HOLD_STATUS_ID);
        led_status_clear(DONE_STATUS_ID);
      }
    }

    pressed_prev = pressed;
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
  }
}

void boot_button_init(void) {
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
