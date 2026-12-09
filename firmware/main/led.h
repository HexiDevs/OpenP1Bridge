#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Status LED service
// ------------------
// A small, generic indicator engine for the on-board addressable LED(s).
// Modules do not drive the strip directly; they publish named statuses with a
// colour and an animation, and the engine renders the highest-priority one.
// This keeps animations smooth and avoids two tasks fighting over the pixel.

typedef enum {
  LED_PATTERN_SOLID = 0,
  LED_PATTERN_BLINK,
  LED_PATTERN_BREATHE,
  LED_PATTERN_PULSE,
  LED_PATTERN_DOUBLE_BLINK,
  LED_PATTERN_RAINBOW,
} led_pattern_t;

typedef struct {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  led_pattern_t pattern;
  uint16_t period_ms; // 0 -> default for the pattern
  uint8_t duty;       // 0-100, on-time for LED_PATTERN_BLINK
} led_style_t;

// Higher values win when several statuses are active. Ties go to the status
// that was set most recently.
typedef enum {
  LED_PRIO_BOOT = 10,
  LED_PRIO_IDLE = 20,
  LED_PRIO_NETWORK = 30,
  LED_PRIO_P1 = 40,
  LED_PRIO_OTA = 50,
  LED_PRIO_ALERT = 60,
  LED_PRIO_CRITICAL = 70,
  LED_PRIO_BUTTON = 80,
} led_priority_t;

// Initialise the strip and start the render task. The starting brightness is
// taken from the active `ledBrightness` setting. Call once at boot.
void led_init(void);

// Live global brightness, 0-255. Scales every pattern.
void led_set_brightness(uint8_t brightness);
uint8_t led_get_brightness(void);

// Publish (or update) a named status. `id` is copied, so string literals are
// fine. The status stays active until cleared or replaced by a higher-priority
// one. A NULL style clears the status.
void led_status_set(const char *id, led_priority_t prio,
                    const led_style_t *style);

// Convenience wrapper for the common "colour + pattern" case.
void led_status_set_color(const char *id, led_priority_t prio, uint8_t r,
                          uint8_t g, uint8_t b, led_pattern_t pattern,
                          uint16_t period_ms);

// Like led_status_set(), but the status expires automatically after `ttl_ms`.
void led_status_set_for(const char *id, led_priority_t prio,
                        const led_style_t *style, uint32_t ttl_ms);

// Remove a named status (no-op when it is not active).
void led_status_clear(const char *id);
void led_status_clear_all(void);

// One-shot alert, e.g. led_flash(255, 0, 0, 200).
void led_flash(uint8_t r, uint8_t g, uint8_t b, uint16_t ms);

const char *led_pattern_name(led_pattern_t pattern);

// Introspection for the status payload / web UI. Returns false when nothing is
// active. `id`, `style` and `prio` may be NULL.
bool led_get_active(char *id, size_t id_len, led_style_t *style,
                    led_priority_t *prio);
