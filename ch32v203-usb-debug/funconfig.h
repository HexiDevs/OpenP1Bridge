
#ifndef _FUNCONFIG_H
#define _FUNCONFIG_H

/* Clock configuration */
#define FUNCONF_USE_HSE 1
#define FUNCONF_USE_HSI 0
#define FUNCONF_USE_PLL 1
#define FUNCONF_PLL_MULTIPLIER 18

/* System configuration */
#define FUNCONF_ENABLE_HPE 0
#define FUNCONF_USE_CLK_SEC 0
#define FUNCONF_ICACHE_EN 1

/* Disable unused debug output */
#define FUNCONF_USE_DEBUGPRINTF 0
#define FUNCONF_USE_UARTPRINTF 0
#define FUNCONF_USE_USBPRINTF 0

/* USB power configuration */
#define FUNCONF_USE_5V_VDD 0

/* Disable hardfault debug output */
#define FUNCONF_DEBUG_HARDFAULT 0

#endif
