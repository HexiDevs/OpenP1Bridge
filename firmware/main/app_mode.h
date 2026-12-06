#pragma once

// Top-level runtime mode. The device boots as a detached ESP-NOW node; a short
// press on BOOT switches to the normal Wi-Fi mode.
typedef enum {
  APP_MODE_STANDALONE = 0,
  APP_MODE_ESPNOW,
} app_mode_t;

void app_mode_set(app_mode_t mode);
app_mode_t app_mode_get(void);
const char *app_mode_name(app_mode_t mode);
