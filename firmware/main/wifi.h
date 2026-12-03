#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  bool connected;
  char ssid[33];
  char ip[16];
  int8_t rssi;
} wifi_status_t;

// Bring up Wi-Fi in station mode using the active (NVS-backed) credentials and
// set the netif hostname. Requires NVS + settings to be initialised first.
void wifi_init(void);

// Snapshot of the current station connection state.
wifi_status_t wifi_get_status(void);
