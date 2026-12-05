#include "led.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "sdkconfig.h"

#define LED_GPIO CONFIG_LED_GPIO
#define LED_COUNT CONFIG_LED_COUNT
#define LED_BRIGHTNESS_DEFAULT 30 // 0-255
#define LED_RENDER_MS 20
#define LED_STATUS_MAX 12
#define LED_ID_MAX 24

static const char *TAG = APP_LOG_TAG;

typedef struct {
  bool used;
  char id[LED_ID_MAX];
  led_priority_t prio;
  led_style_t style;
  int64_t expires_ms; // 0 = never
  uint32_t seq;       // tie-break: newest wins
} led_slot_t;

static led_slot_t s_slots[LED_STATUS_MAX];
static SemaphoreHandle_t s_lock = NULL;
static uint32_t s_seq = 0;
static volatile uint8_t s_brightness = LED_BRIGHTNESS_DEFAULT;
static led_strip_handle_t s_strip = NULL;
static bool s_last_valid = false;
static uint8_t s_last_r = 0;
static uint8_t s_last_g = 0;
static uint8_t s_last_b = 0;
static char s_logged_id[LED_ID_MAX] = "";

static uint16_t default_period(led_pattern_t pattern) {
  switch (pattern) {
  case LED_PATTERN_BLINK:
    return 500;
  case LED_PATTERN_BREATHE:
    return 2000;
  case LED_PATTERN_PULSE:
    return 1000;
  case LED_PATTERN_DOUBLE_BLINK:
    return 1200;
  case LED_PATTERN_RAINBOW:
    return 3600;
  case LED_PATTERN_SOLID:
  default:
    return 0;
  }
}

const char *led_pattern_name(led_pattern_t pattern) {
  switch (pattern) {
  case LED_PATTERN_SOLID:
    return "solid";
  case LED_PATTERN_BLINK:
    return "blink";
  case LED_PATTERN_BREATHE:
    return "breathe";
  case LED_PATTERN_PULSE:
    return "pulse";
  case LED_PATTERN_DOUBLE_BLINK:
    return "double_blink";
  case LED_PATTERN_RAINBOW:
    return "rainbow";
  default:
    return "unknown";
  }
}

// HSV -> RGB with saturation/value in 0-255. Used for the rainbow pattern.
static void hsv_to_rgb(uint16_t hue, uint8_t sat, uint8_t val, uint8_t *r,
                       uint8_t *g, uint8_t *b) {
  hue %= 360;
  uint8_t region = (uint8_t)(hue / 60);
  uint8_t remainder = (uint8_t)(((hue - region * 60) * 255) / 60);
  uint8_t p = (uint8_t)((val * (255 - sat)) / 255);
  uint8_t q = (uint8_t)((val * (255 - ((sat * remainder) / 255))) / 255);
  uint8_t t = (uint8_t)((val * (255 - ((sat * (255 - remainder)) / 255))) / 255);

  switch (region) {
  case 0:
    *r = val;
    *g = t;
    *b = p;
    break;
  case 1:
    *r = q;
    *g = val;
    *b = p;
    break;
  case 2:
    *r = p;
    *g = val;
    *b = t;
    break;
  case 3:
    *r = p;
    *g = q;
    *b = val;
    break;
  case 4:
    *r = t;
    *g = p;
    *b = val;
    break;
  default:
    *r = val;
    *g = p;
    *b = q;
    break;
  }
}

// 0-255 intensity for the current phase of a pattern.
static uint8_t pattern_level(led_pattern_t pattern, uint16_t period,
                             uint8_t duty, int64_t now_ms) {
  if (period == 0) {
    period = default_period(pattern);
  }
  if (period == 0) {
    return 255;
  }

  uint32_t phase = (uint32_t)(now_ms % period);

  switch (pattern) {
  case LED_PATTERN_BLINK: {
    uint32_t on = (uint32_t)period * (duty ? duty : 50) / 100;
    return phase < on ? 255 : 0;
  }
  case LED_PATTERN_BREATHE: {
    uint32_t half = period / 2;
    if (half == 0) {
      return 255;
    }
    return (uint8_t)(phase < half ? (phase * 255) / half
                                  : ((period - phase) * 255) / half);
  }
  case LED_PATTERN_PULSE: {
    uint32_t fade = period / 4;
    if (fade == 0) {
      return 255;
    }
    return phase < fade ? (uint8_t)(255 - (phase * 255) / fade) : 0;
  }
  case LED_PATTERN_DOUBLE_BLINK: {
    uint32_t on = period / 8;
    uint32_t second = on * 2;
    return (phase < on || (phase >= second && phase < second + on)) ? 255 : 0;
  }
  case LED_PATTERN_SOLID:
  case LED_PATTERN_RAINBOW:
  default:
    return 255;
  }
}

static void write_pixel(uint8_t r, uint8_t g, uint8_t b) {
  if (!s_strip) {
    return;
  }
  if (s_last_valid && r == s_last_r && g == s_last_g && b == s_last_b) {
    return;
  }

  for (int i = 0; i < LED_COUNT; i++) {
    led_strip_set_pixel(s_strip, (uint32_t)i, r, g, b);
  }
  if (led_strip_refresh(s_strip) == ESP_OK) {
    s_last_r = r;
    s_last_g = g;
    s_last_b = b;
    s_last_valid = true;
  }
}

// Copy the highest-priority, non-expired status. Expired slots are reclaimed.
static bool resolve_active(int64_t now_ms, led_slot_t *out) {
  if (!s_lock) {
    return false;
  }

  bool found = false;
  led_slot_t best = {0};

  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (int i = 0; i < LED_STATUS_MAX; i++) {
    led_slot_t *slot = &s_slots[i];
    if (!slot->used) {
      continue;
    }
    if (slot->expires_ms && now_ms >= slot->expires_ms) {
      slot->used = false;
      continue;
    }
    if (!found || slot->prio > best.prio ||
        (slot->prio == best.prio && slot->seq > best.seq)) {
      best = *slot;
      found = true;
    }
  }
  xSemaphoreGive(s_lock);

  if (found) {
    *out = best;
  }
  return found;
}

static void led_task(void *arg) {
  (void)arg;

  while (1) {
    int64_t now_ms = esp_timer_get_time() / 1000;
    led_slot_t active;
    bool have = resolve_active(now_ms, &active);

    if (have) {
      uint8_t r;
      uint8_t g;
      uint8_t b;
      if (active.style.pattern == LED_PATTERN_RAINBOW) {
        uint16_t hue = (uint16_t)((now_ms / 20) % 360);
        hsv_to_rgb(hue, 255, 255, &r, &g, &b);
      } else {
        uint8_t level =
            pattern_level(active.style.pattern, active.style.period_ms,
                          active.style.duty, now_ms);
        r = (uint8_t)((active.style.r * level) / 255);
        g = (uint8_t)((active.style.g * level) / 255);
        b = (uint8_t)((active.style.b * level) / 255);
      }

      uint8_t brightness = s_brightness;
      write_pixel((uint8_t)((r * brightness) / 255),
                  (uint8_t)((g * brightness) / 255),
                  (uint8_t)((b * brightness) / 255));

      if (strncmp(s_logged_id, active.id, sizeof(s_logged_id)) != 0) {
        ESP_LOGI(TAG, "LED status: %s (%s)", active.id,
                 led_pattern_name(active.style.pattern));
        snprintf(s_logged_id, sizeof(s_logged_id), "%s", active.id);
      }
    } else {
      write_pixel(0, 0, 0);
      if (s_logged_id[0] != '\0') {
        ESP_LOGI(TAG, "LED status: off");
        s_logged_id[0] = '\0';
      }
    }

    vTaskDelay(pdMS_TO_TICKS(LED_RENDER_MS));
  }
}

void led_init(void) {
  int configured = settings_get_int("ledBrightness", LED_BRIGHTNESS_DEFAULT);
  if (configured < 0) {
    configured = 0;
  } else if (configured > 255) {
    configured = 255;
  }
  s_brightness = (uint8_t)configured;

  s_lock = xSemaphoreCreateMutex();
  if (!s_lock) {
    ESP_LOGE(TAG, "Failed to create LED lock");
    return;
  }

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
    ESP_LOGE(TAG, "Failed to initialize LED strip on GPIO %d", LED_GPIO);
    s_strip = NULL;
  }

  // Show a boot indicator until led_status_start() takes over.
  led_status_set_color("boot", LED_PRIO_BOOT, 255, 255, 255,
                       LED_PATTERN_BREATHE, 1200);

  xTaskCreate(led_task, "led", 3072, NULL, 4, NULL);
}

void led_set_brightness(uint8_t brightness) { s_brightness = brightness; }

uint8_t led_get_brightness(void) { return s_brightness; }

void led_status_set(const char *id, led_priority_t prio,
                    const led_style_t *style) {
  if (!id) {
    return;
  }
  if (!style) {
    led_status_clear(id);
    return;
  }
  if (!s_lock) {
    return;
  }

  led_style_t copy = *style;
  if (copy.period_ms == 0) {
    copy.period_ms = default_period(copy.pattern);
  }
  if (copy.duty > 100) {
    copy.duty = 100;
  }

  xSemaphoreTake(s_lock, portMAX_DELAY);

  int slot = -1;
  int free_slot = -1;
  int lowest = -1;

  for (int i = 0; i < LED_STATUS_MAX; i++) {
    led_slot_t *entry = &s_slots[i];
    if (entry->used && strncmp(entry->id, id, LED_ID_MAX) == 0) {
      slot = i;
      break;
    }
    if (!entry->used && free_slot < 0) {
      free_slot = i;
    }
    if (entry->used && (lowest < 0 || entry->prio < s_slots[lowest].prio)) {
      lowest = i;
    }
  }

  if (slot < 0) {
    if (free_slot >= 0) {
      slot = free_slot;
    } else if (lowest >= 0 && s_slots[lowest].prio <= prio) {
      slot = lowest;
    }
  }

  if (slot >= 0) {
    led_slot_t *entry = &s_slots[slot];
    entry->used = true;
    snprintf(entry->id, sizeof(entry->id), "%s", id);
    entry->prio = prio;
    entry->style = copy;
    entry->expires_ms = 0;
    entry->seq = ++s_seq;
  }

  xSemaphoreGive(s_lock);
}

void led_status_set_color(const char *id, led_priority_t prio, uint8_t r,
                          uint8_t g, uint8_t b, led_pattern_t pattern,
                          uint16_t period_ms) {
  led_style_t style = {
      .r = r,
      .g = g,
      .b = b,
      .pattern = pattern,
      .period_ms = period_ms,
      .duty = 50,
  };
  led_status_set(id, prio, &style);
}

void led_status_set_for(const char *id, led_priority_t prio,
                        const led_style_t *style, uint32_t ttl_ms) {
  led_status_set(id, prio, style);
  if (!id || !style || ttl_ms == 0 || !s_lock) {
    return;
  }

  int64_t expires = esp_timer_get_time() / 1000 + ttl_ms;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (int i = 0; i < LED_STATUS_MAX; i++) {
    if (s_slots[i].used && strncmp(s_slots[i].id, id, LED_ID_MAX) == 0) {
      s_slots[i].expires_ms = expires;
      break;
    }
  }
  xSemaphoreGive(s_lock);
}

void led_status_clear(const char *id) {
  if (!id || !s_lock) {
    return;
  }

  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (int i = 0; i < LED_STATUS_MAX; i++) {
    if (s_slots[i].used && strncmp(s_slots[i].id, id, LED_ID_MAX) == 0) {
      s_slots[i].used = false;
      break;
    }
  }
  xSemaphoreGive(s_lock);
}

void led_status_clear_all(void) {
  if (!s_lock) {
    return;
  }

  xSemaphoreTake(s_lock, portMAX_DELAY);
  memset(s_slots, 0, sizeof(s_slots));
  xSemaphoreGive(s_lock);
}

void led_flash(uint8_t r, uint8_t g, uint8_t b, uint16_t ms) {
  led_style_t style = {
      .r = r,
      .g = g,
      .b = b,
      .pattern = LED_PATTERN_SOLID,
      .period_ms = 0,
      .duty = 100,
  };
  led_status_set_for("__flash", LED_PRIO_CRITICAL, &style, ms);
}

bool led_get_active(char *id, size_t id_len, led_style_t *style,
                    led_priority_t *prio) {
  led_slot_t active;
  if (!resolve_active(esp_timer_get_time() / 1000, &active)) {
    return false;
  }
  if (id && id_len > 0) {
    snprintf(id, id_len, "%s", active.id);
  }
  if (style) {
    *style = active.style;
  }
  if (prio) {
    *prio = active.prio;
  }
  return true;
}
