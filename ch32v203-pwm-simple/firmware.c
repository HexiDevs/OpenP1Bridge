/*
 * Absolute minimum CH32V203 PA3 PWM test.
 *
 * PA3 = TIM2_CH4, 1 kHz PWM:
 *   50% duty for 500 ms, then 0% for 500 ms.
 *
 * No USB, no bootloader, no metadata. Flash this single image at
 * 0x08000000 with the WCH ROM bootloader (BOOT0=1).
 *
 * A normal LED on PA3 will blink:
 *   PA3 --- 330R --- LED anode
 *   LED cathode --- GND
 *
 * A WS2812B will NOT light from this 1 kHz PWM test signal.
 */

#include "ch32fun.h"

#define PWM_TOP 999u
#define PWM_PSC (FUNCONF_SYSTEM_CORE_CLOCK / 1000000u - 1u)

static void pwm_init(void)
{
    RCC->APB2PCENR |= RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO;
    RCC->APB1PCENR |= RCC_APB1Periph_TIM2;

    /* PA3 alternate-function push-pull. TIM2_CH4 is the default mapping. */
    GPIOA->CFGLR = (GPIOA->CFGLR & ~(0xFu << (3 * 4))) |
                   ((uint32_t)GPIO_CFGLR_OUT_10Mhz_AF_PP << (3 * 4));

    TIM2->CTLR1 = 0;
    TIM2->PSC = PWM_PSC;
    TIM2->ATRLR = PWM_TOP;
    TIM2->CH4CVR = 0;
    TIM2->CHCTLR2 = (uint16_t)((TIM2->CHCTLR2 & ~(TIM_OC4M | TIM_OC4PE)) |
                               (0x6u << 12));   /* PWM mode 1 */
    TIM2->CCER |= TIM_CC4E;
    TIM2->CTLR1 |= TIM_ARPE;
    TIM2->SWEVGR = TIM_UG;
    TIM2->INTFR = 0;
    TIM2->CTLR1 |= TIM_CEN;
}

static void pwm_duty(uint16_t duty)
{
    if (duty > PWM_TOP) {
        duty = PWM_TOP;
    }
    TIM2->CH4CVR = duty;
}

int main(void)
{
    SystemInit();
    funGpioInitAll();
    pwm_init();

    while (1) {
        pwm_duty(500);   /* 50% for 500 ms */
        Delay_Ms(500);
        pwm_duty(0);     /* off for 500 ms */
        Delay_Ms(500);
    }
}
