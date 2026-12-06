# WS2812B reference driver

This is the original TIM2_CH4 PWM + DMA WS2812B driver. It is **not compiled**
by the current PWM-test build.

The current app is `app/app.c` + `app/pwm_pa3.c`, which outputs a plain 1 kHz
PWM blink on PA3. That is intentional: it proves the PA3/TIM2_CH4 pin, timer
and wiring without any WS2812 protocol involved.

To go back to WS2812B later:

1. Add `ws2812_reference/ws2812_pa3.c` to `ADDITIONAL_C_FILES` in
   `app/Makefile` and add `-Iws2812_reference` to `EXTRA_CFLAGS`.
2. Replace the PWM blink in `app/app.c` with the HSV/`ws2812_send_grb` code.
3. Rebuild and flash.

A WS2812B will not light from the plain 1 kHz PWM test signal.
