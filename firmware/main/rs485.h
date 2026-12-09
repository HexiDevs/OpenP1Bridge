#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

// RS485 service for the TD301D485H-E transceiver module.
//
// The module's CON pin is active-low for transmit (low = drive the bus, high =
// receive). The service owns one UART and provides a serialised half-duplex
// send plus a raw receive for a Modbus slave on top. On targets without the
// transceiver (CONFIG_RS485_ENABLED off) every entry point is a safe no-op.

// Install the UART driver and configure the direction pin. `baud` and
// `even_parity` describe the Modbus serial line (8 data bits, 1 stop bit).
// Safe to call once during boot.
void rs485_start(uint32_t baud, bool even_parity);

// Start a "Hello World" heartbeat every 5 s. Used for board bring-up when no
// emulation profile is active. Only takes effect after rs485_start().
void rs485_start_hello(void);

// Release the UART and stop the heartbeat. Safe to call when not started.
void rs485_stop(void);

// Send `len` bytes on the RS485 bus, driving the direction pin for the
// duration. Serialised with a mutex so multiple callers may share the service.
esp_err_t rs485_send(const void *data, size_t len);

// Read up to `len` raw bytes, waiting at most `timeout_ms`. Returns the number
// of bytes read (0 on timeout, -1 on error or when the service is disabled).
int rs485_recv(void *data, size_t len, uint32_t timeout_ms);

// Discard anything pending in the RX buffer (e.g. the echo of our own reply).
void rs485_flush_rx(void);
