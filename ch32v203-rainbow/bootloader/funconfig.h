#ifndef _FUNCONFIG_H
#define _FUNCONFIG_H

/* No printf: the bootloader talks a tiny line protocol over USB CDC. */
#define FUNCONF_USE_DEBUGPRINTF  0
#define FUNCONF_USE_UARTPRINTF   0
#define FUNCONF_USE_USBPRINTF    0
#define FUNCONF_NULL_PRINTF      1

#define FUNCONF_DEBUG_HARDFAULT  0
#define FUNCONF_USE_CLK_SEC      0
#define FUNCONF_SYSTICK_USE_HCLK 1

#ifndef HSE_VALUE
#define HSE_VALUE 8000000
#endif

/*
 * 48 MHz from the crystal (8 MHz on most CH32V203 boards).
 *
 * 48 MHz is deliberately used here: the CH32V203 fast flash page
 * program/erase path is only valid at <= 120 MHz, and 48 MHz is also a
 * valid USB clock (USBPRE = /1).  The app runs at 144 MHz.
 *
 * Build with USE_HSI=1 if your board has no crystal.
 */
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

#define USB_VID          0x1209
#define USB_PID          0x2031
#define USB_PRODUCT      u"CH32V203 Bootloader"
#define USB_MANUFACTURER u"ch32v203-rainbow"

#endif
