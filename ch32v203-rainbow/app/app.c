/*
 * CH32V203 PA3 PWM test + USB-C reflash + USB debug output.
 *
 * Current behavior: 1 kHz PWM on PA3 (TIM2_CH4), 50% for 500 ms, then 0%
 * for 500 ms. A normal LED on PA3 should blink at 1 Hz. A WS2812B will NOT
 * light from this signal; this build is only for checking the pin/wiring.
 *
 * The USB CDC port also prints a boot banner and an "alive" heartbeat once
 * per second. Open the app's COM port at 115200 8N1 to see it.
 *
 * The USB CDC "BOOT" command is still here so the resident bootloader can
 * update app.bin over USB-C without BOOT0.
 */

#include "ch32fun.h"
#include "fsusb.h"
#include "usb_cdc.h"
#include "pwm_pa3.h"
#include "protocol.h"

#include <stdio.h>
#include <string.h>

static void debug(const char *s)
{
    usb_cdc_write_try(s, (uint32_t)strlen(s));
}

static void enter_bootloader(void)
{
    RCC->APB1PCENR |= RCC_APB1Periph_PWR | RCC_APB1Periph_BKP;
    PWR->CTLR |= PWR_CTLR_DBP;
    BKP->DATAR1 = BL_BOOT_MAGIC;
    (void)BKP->DATAR1;          /* make sure the write reached the backup domain */
    NVIC_SystemReset();
}

static void on_line(const char *line)
{
    if (line[0] == 'B' && line[1] == 'O' && line[2] == 'O' &&
        line[3] == 'T' && line[4] == 0) {
        debug("BOOT received, entering USB bootloader\r\n");
        usb_cdc_write("OK\n", 3);
        Delay_Ms(100);
        enter_bootloader();
    }
}

static void hold(uint16_t duty, uint32_t ms)
{
    pwm_pa3_set_duty(duty);
    for (uint32_t i = 0; i < ms / 10; i++) {
        usb_cdc_poll();
        Delay_Ms(10);
    }
}

int main(void)
{
    SystemInit();
    funGpioInitAll();

    pwm_pa3_init();
    usb_cdc_init();
    usb_cdc_set_line_handler(on_line);

    debug("CH32V203 PWM test\r\n");
    debug("PA3 = TIM2_CH4, 1 kHz\r\n");
    debug("500 ms 50%, 500 ms 0%\r\n");
    debug("send BOOT to enter USB bootloader\r\n");

    uint32_t beats = 0;
    uint64_t last_beat = SysTick->CNT;

    while (1) {
        hold(500, 500);   /* 50% duty for 500 ms */
        hold(0, 500);     /* off for 500 ms */

        if (SysTick->CNT - last_beat >= (uint64_t)FUNCONF_SYSTEM_CORE_CLOCK) {
            last_beat = SysTick->CNT;
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "alive %u\r\n", (unsigned)++beats);
            if (n > 0) {
                usb_cdc_write_try(buf, (uint32_t)n);
            }
        }
    }
}
