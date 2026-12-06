/*
 * Dead-simple 1 kHz PWM on PA3 (TIM2_CH4).
 *
 * The app runs at 48 MHz, so TIM2 also runs at 48 MHz (APB1 is /2).
 * PSC = 47   -> 1 MHz timer tick
 * ARR = 999  -> 1 kHz PWM
 * duty 0..1000
 *
 * This is only for proving that PA3/TIM2_CH4 and the wiring work. It is
 * NOT a WS2812 signal. A WS2812B will not light from this.
 */

#include "ch32fun.h"
#include "pwm_pa3.h"

#define PWM_TOP 999u
#define PWM_PSC (FUNCONF_SYSTEM_CORE_CLOCK / 1000000u - 1u)

void pwm_pa3_init(void)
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

void pwm_pa3_set_duty(uint16_t duty)
{
    if (duty > PWM_TOP) {
        duty = PWM_TOP;
    }
    TIM2->CH4CVR = duty;
}
