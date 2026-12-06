#include "app_mode.h"

static app_mode_t s_mode = APP_MODE_BRIDGE;

void app_mode_set(app_mode_t mode) { s_mode = mode; }

app_mode_t app_mode_get(void) { return s_mode; }

const char *app_mode_name(app_mode_t mode) {
  (void)mode;
  return "bridge";
}
