#pragma once

// The firmware has a single runtime mode: the normal Wi-Fi/web stack plus
// ESP-NOW on the same radio. ESP-NOW is active whenever a peer is paired.
typedef enum {
  APP_MODE_BRIDGE = 0,
} app_mode_t;

void app_mode_set(app_mode_t mode);
app_mode_t app_mode_get(void);
const char *app_mode_name(app_mode_t mode);
