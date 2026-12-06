#ifndef CH32V203_RAINBOW_WS2812_PA3_H
#define CH32V203_RAINBOW_WS2812_PA3_H

#include <stdint.h>

void ws2812_init(void);
void ws2812_send_grb(uint8_t g, uint8_t r, uint8_t b);

#endif
