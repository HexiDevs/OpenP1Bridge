#include "app_mode.h"

static app_mode_t s_mode = APP_MODE_STANDALONE;

void app_mode_set(app_mode_t mode) { s_mode = mode; }

app_mode_t app_mode_get(void) { return s_mode; }

const char *app_mode_name(app_mode_t mode) {
  switch (mode) {
  case APP_MODE_ESPNOW:
    return "espnow";
  case APP_MODE_STANDALONE:
  default:
    return "standalone";
  }
}
