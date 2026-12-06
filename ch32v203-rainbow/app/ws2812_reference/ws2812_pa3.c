/*
 * One WS2812B on PA3 (TIM2_CH4), driven by TIM2 PWM + DMA.
 *
 * No bit-banging: the timer generates the 800 kHz waveform and DMA
 * loads the duty cycle for every bit.  This is much more forgiving of
 * interrupt latency and flash wait states than a software delay loop.
 *
 * Timing is calibrated for a 144 MHz TIM2 clock:
 *   period = 180 ticks = 1.25 us
 *   '0'    =  50 ticks high
 *   '1'    = 101 ticks high
 *   reset  =  64 periods low (80 us)
 */

#include "ch32fun.h"
#include "ws2812_pa3.h"

#if FUNCONF_SYSTEM_CORE_CLOCK != 144000000
#error "ws2812_pa3.c is calibrated for 144 MHz; update WS_PERIOD/WS_T0H/WS_T1H"
#endif

#define WS_BITS          24u
#define WS_PERIOD        180u
#define WS_T0H           50u
#define WS_T1H           101u
#define WS_RESET_PERIODS 64u
#define WS_BUF_LEN       (WS_BITS + WS_RESET_PERIODS)

static uint16_t ws_buf[WS_BUF_LEN];

void ws2812_init(void)
{
    RCC->APB2PCENR |= RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO;
    RCC->APB1PCENR |= RCC_APB1Periph_TIM2;
    RCC->AHBPCENR |= RCC_AHBPeriph_DMA1;

    /* PA3 alternate function push-pull. TIM2_CH4 is the reset/default pin. */
    GPIOA->CFGLR = (GPIOA->CFGLR & ~(0xFu << (3 * 4))) |
                   ((uint32_t)GPIO_CFGLR_OUT_10Mhz_AF_PP << (3 * 4));

    /* TIM2: 800 kHz PWM on channel 4. */
    TIM2->CTLR1 = 0;
    TIM2->PSC = 0;
    TIM2->ATRLR = WS_PERIOD - 1;
    TIM2->CH4CVR = 0;
    TIM2->CHCTLR2 = (uint16_t)((TIM2->CHCTLR2 & ~(TIM_OC4M | TIM_OC4PE)) |
                               (0x6u << 12));   /* PWM mode 1, no preload */
    TIM2->CCER |= TIM_CC4E;
    TIM2->CTLR1 |= TIM_ARPE;
    TIM2->SWEVGR = TIM_UG;
    TIM2->INTFR = 0;
    TIM2->DMAINTENR |= TIM_UDE;                /* update -> DMA request */

    /* DMA1 channel 2 is TIM2_UP on CH32V20x. */
    DMA1_Channel2->CFGR = 0;
    DMA1_Channel2->PADDR = (uint32_t)&TIM2->CH4CVR;
    DMA1_Channel2->MADDR = (uint32_t)ws_buf;
    DMA1_Channel2->CNTR = 0;
    DMA1_Channel2->CFGR = DMA_CFGR2_DIR | DMA_CFGR2_MINC |
                          DMA_CFGR2_PSIZE_0 | DMA_CFGR2_MSIZE_0 |
                          DMA_CFGR2_PL_1;
}

void ws2812_send_grb(uint8_t g, uint8_t r, uint8_t b)
{
    uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | (uint32_t)b;

    for (uint32_t i = 0; i < WS_BITS; i++) {
        ws_buf[i] = (grb & (1u << (WS_BITS - 1 - i))) ? WS_T1H : WS_T0H;
    }
    for (uint32_t i = 0; i < WS_RESET_PERIODS; i++) {
        ws_buf[WS_BITS + i] = 0;
    }

    /* Make sure the line is low and the timer is stopped. */
    TIM2->CTLR1 &= ~TIM_CEN;
    TIM2->CNT = 0;
    TIM2->CH4CVR = 0;

    DMA1_Channel2->CFGR &= ~DMA_CFGR2_EN;
    DMA1->INTFCR = DMA1_IT_TC2 | DMA1_IT_HT2 | DMA1_IT_TE2 | DMA1_IT_GL2;
    DMA1_Channel2->CNTR = WS_BUF_LEN;
    DMA1_Channel2->MADDR = (uint32_t)ws_buf;
    DMA1_Channel2->CFGR |= DMA_CFGR2_EN;

    /* First timer period is low; the update event then feeds bit 0. */
    TIM2->CTLR1 |= TIM_CEN;

    uint32_t guard = 0;
    while (!(DMA1->INTFR & DMA1_IT_TC2)) {
        if (++guard > 1000000u) {
            break;
        }
    }

    TIM2->CTLR1 &= ~TIM_CEN;
    DMA1_Channel2->CFGR &= ~DMA_CFGR2_EN;
    DMA1->INTFCR = DMA1_IT_TC2 | DMA1_IT_HT2 | DMA1_IT_TE2 | DMA1_IT_GL2;
}
