#pragma once

#include <stdint.h>

// Initialise the WS2812 status LED and start the rainbow animation task.
// The starting brightness is taken from the active settings.
void led_init(void);

uint8_t led_get_brightness(void);
void led_set_brightness(uint8_t brightness);
