#pragma once

#include <stdbool.h>
#include <stdint.h>

#define WIFI_SCAN_MAX 24

typedef struct {
  bool connected;
  bool ap_mode;
  char ssid[33];
  char ip[16];
  int8_t rssi;
} wifi_status_t;

typedef struct {
  char ssid[33];
  int8_t rssi;
  bool secure;
} wifi_ap_t;

// Bring up Wi-Fi using the active (NVS-backed) settings:
//   - apMode            -> start a soft access point instead of connecting
//   - ipMode=static     -> apply `ipAddress` (otherwise DHCP)
//   - wifiSsid/Password -> station credentials (or the AP name/password)
// Also sets the netif hostname. Requires NVS + settings to be initialised.
void wifi_init(void);

// Snapshot of the current connection state.
wifi_status_t wifi_get_status(void);

// Blocking scan for nearby networks; returns the number written to `out`
// (up to `max`).
int wifi_scan(wifi_ap_t *out, int max);
