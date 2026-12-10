#include "pin_lock.h"

#include <string.h>

#include "app_config.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_timer.h"

// Longest passcode (6 digits) plus the terminating NUL.
#define PIN_LOCK_PIN_MAX 8

#define PIN_LOCK_MAX_ATTEMPTS 5
#define PIN_LOCK_LOCKOUT_MS (60 * 1000)

// Upper bound on socket descriptors we track (matches the status pusher).
#define PIN_LOCK_FD_MAX 64

static const char *TAG = APP_LOG_TAG;

static bool s_enabled = false;
static char s_pin[PIN_LOCK_PIN_MAX] = {0};

static bool s_fd_auth[PIN_LOCK_FD_MAX] = {0};
static int s_failed = 0;
static int64_t s_locked_until_ms = 0;

// Constant-time comparison so a wrong passcode takes the same time regardless
// of how many leading digits matched.
static bool pin_equal(const char *a, const char *b) {
  size_t la = strlen(a);
  size_t lb = strlen(b);
  if (la != lb) {
    return false;
  }
  uint8_t diff = 0;
  for (size_t i = 0; i < la; i++) {
    diff |= (uint8_t)(a[i] ^ b[i]);
  }
  return diff == 0;
}

void pin_lock_init(void) {
  s_enabled = false;
  s_pin[0] = '\0';
  s_failed = 0;
  s_locked_until_ms = 0;

  if (!settings_get_bool("pinEnabled", false)) {
    return;
  }

  const char *pin = settings_get_string("pin", "");
  if (!pin_lock_valid_pin(pin)) {
    ESP_LOGW(TAG, "Passcode lock was enabled but the stored passcode is "
                  "unusable; lock disabled");
    return;
  }

  strncpy(s_pin, pin, sizeof(s_pin) - 1);
  s_pin[sizeof(s_pin) - 1] = '\0';
  s_enabled = true;
  ESP_LOGI(TAG, "Passcode lock enabled");
}

bool pin_lock_enabled(void) { return s_enabled; }

bool pin_lock_valid_pin(const char *pin) {
  if (!pin) {
    return false;
  }
  size_t len = strlen(pin);
  if (len < 4 || len > 6) {
    return false;
  }
  for (size_t i = 0; i < len; i++) {
    if (pin[i] < '0' || pin[i] > '9') {
      return false;
    }
  }
  return true;
}

pin_lock_result_t pin_lock_verify(const char *pin, int *attempts_left,
                                  int *retry_after_s) {
  if (retry_after_s) {
    *retry_after_s = 0;
  }
  if (attempts_left) {
    *attempts_left = PIN_LOCK_MAX_ATTEMPTS - s_failed;
  }

  if (!s_enabled) {
    return PIN_LOCK_OK;
  }

  int64_t now = esp_timer_get_time() / 1000;
  if (s_locked_until_ms > now) {
    if (retry_after_s) {
      *retry_after_s = (int)((s_locked_until_ms - now + 999) / 1000);
    }
    return PIN_LOCK_RATE_LIMITED;
  }

  if (pin_lock_valid_pin(pin) && pin_equal(pin, s_pin)) {
    s_failed = 0;
    s_locked_until_ms = 0;
    return PIN_LOCK_OK;
  }
  s_failed++;

  if (s_failed >= PIN_LOCK_MAX_ATTEMPTS) {
    s_failed = 0;
    s_locked_until_ms = now + PIN_LOCK_LOCKOUT_MS;
    if (retry_after_s) {
      *retry_after_s = PIN_LOCK_LOCKOUT_MS / 1000;
    }
    if (attempts_left) {
      *attempts_left = PIN_LOCK_MAX_ATTEMPTS;
    }
    ESP_LOGW(TAG, "Too many passcode attempts; locked out");
    return PIN_LOCK_RATE_LIMITED;
  }

  if (attempts_left) {
    *attempts_left = PIN_LOCK_MAX_ATTEMPTS - s_failed;
  }
  return PIN_LOCK_WRONG;
}

int pin_lock_retry_after_s(void) {
  int64_t now = esp_timer_get_time() / 1000;
  if (s_locked_until_ms > now) {
    return (int)((s_locked_until_ms - now + 999) / 1000);
  }
  return -1;
}

void pin_lock_mark_connect(int fd) {
  if (fd >= 0 && fd < PIN_LOCK_FD_MAX) {
    s_fd_auth[fd] = false;
  }
}

void pin_lock_mark_gone(int fd) {
  if (fd >= 0 && fd < PIN_LOCK_FD_MAX) {
    s_fd_auth[fd] = false;
  }
}

void pin_lock_fd_unlock(int fd) {
  if (fd >= 0 && fd < PIN_LOCK_FD_MAX) {
    s_fd_auth[fd] = true;
  }
}

bool pin_lock_fd_authenticated(int fd) {
  if (!s_enabled) {
    return true;
  }
  if (fd < 0 || fd >= PIN_LOCK_FD_MAX) {
    return false;
  }
  return s_fd_auth[fd];
}
