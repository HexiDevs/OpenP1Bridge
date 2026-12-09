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
//
// The UART bit rate can be measured with the ESP32-S3 auto-baud hardware;
// parity is configured manually by rs485_start().

// Install the UART driver and configure the direction pin. `baud` and
// `even_parity` describe the Modbus serial line (8 data bits, 1 stop bit).
// Safe to call once during boot.
void rs485_start(uint32_t baud, bool even_parity);

// Start the UART and take the bus out of transmit mode. Call once at boot when
// a SunSpec profile is active.
void rs485_start(uint32_t baud, bool even_parity);

// Release the UART. Safe to call when not started.
void rs485_stop(void);

// Send `len` bytes on the RS485 bus, driving the direction pin for the
// duration. Serialised with a mutex so multiple callers may share the service.
esp_err_t rs485_send(const void *data, size_t len);

// Change the configured line speed after auto-detection.
esp_err_t rs485_set_baudrate(uint32_t baud);
uint32_t rs485_get_baudrate(void);
bool rs485_get_even_parity(void);

// Measure the bit rate of incoming traffic using the UART auto-baud hardware.
// Returns 0 when no valid traffic was seen within `timeout_ms`. Parity is not
// detected by the peripheral and remains whatever rs485_start() configured.
uint32_t rs485_detect_baudrate(uint32_t timeout_ms);

// Read up to `len` raw bytes, waiting at most `timeout_ms`. Returns the number
// of bytes read (0 on timeout, -1 on error or when the service is disabled).
int rs485_recv(void *data, size_t len, uint32_t timeout_ms);

// Discard anything pending in the RX buffer (e.g. the echo of our own reply).
void rs485_flush_rx(void);
