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

// Query the driver for the current station RSSI and store it in the snapshot.
// Cheap, non-blocking; call periodically (the status push does) so the reported
// signal strength stays fresh instead of only being sampled when the link came
// up. A no-op while disconnected or running as an access point.
void wifi_refresh_rssi(void);

// Blocking scan for nearby networks; returns the number written to `out`
// (up to `max`).
int wifi_scan(wifi_ap_t *out, int max);
