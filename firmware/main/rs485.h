#pragma once

#include <stddef.h>

#include "esp_err.h"

// Small RS485 service for the TD301D485H-E transceiver module.
//
// The module's CON pin is active-low for transmit (low = drive the bus,
// high = receive). The service owns UART_NUM_2 by default and sends a
// "Hello World" heartbeat every 5 seconds so the bus can be verified without
// any application protocol on top.

// Install the UART driver, configure the direction pin and start the heartbeat
// task. Safe to call once during boot.
void rs485_start(void);

// Send `len` bytes on the RS485 bus. Serialised with a mutex, so multiple
// callers may share the service. Returns ESP_ERR_NOT_SUPPORTED when the
// service is compiled out (for example on a target without GPIO 40).
esp_err_t rs485_send(const void *data, size_t len);
