#pragma once

// Hardware description of the on-board local P1 input.
//
// Kept in one place so the local DSMR source and the `get_hardware` snapshot
// report the same UART, pin and protocol instead of duplicating literals.

#define P1_LOCAL_UART_PORT 1
#define P1_LOCAL_RX_GPIO 12
#define P1_LOCAL_DEFAULT_BAUD 115200
#define P1_LOCAL_PROTOCOL "DSMR 5.0"