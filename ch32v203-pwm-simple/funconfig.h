#ifndef _FUNCONFIG_H
#define _FUNCONFIG_H

#ifndef HSE_VALUE
#define HSE_VALUE 8000000
#endif

/* No printf/USB/debug in this minimal build. */
#define FUNCONF_USE_DEBUGPRINTF  0
#define FUNCONF_USE_UARTPRINTF   0
#define FUNCONF_USE_USBPRINTF    0
#define FUNCONF_NULL_PRINTF      1
#define FUNCONF_DEBUG_HARDFAULT  0
#define FUNCONF_USE_CLK_SEC      0
#define FUNCONF_SYSTICK_USE_HCLK 1

/* 48 MHz from the 8 MHz crystal. Build with USE_HSI=1 if there is no crystal. */
#if defined(USE_HSI) && USE_HSI
  #define FUNCONF_USE_HSI 1
  #define FUNCONF_USE_HSE 0
  #define FUNCONF_PLL_MULTIPLIER (48000000 / 8000000)
#else
  #define FUNCONF_USE_HSI 0
  #define FUNCONF_USE_HSE 1
  #define FUNCONF_PLL_MULTIPLIER (48000000 / HSE_VALUE)
#endif
#define FUNCONF_SYSTEM_CORE_CLOCK 48000000

#endif
