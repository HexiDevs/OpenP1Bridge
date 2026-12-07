#pragma once

#include <stdbool.h>

// Optional passcode lock for the web UI.
// --------------------------------------
// When enabled, every WebSocket connection starts unauthenticated: it receives
// only a `lock` notification and every command except `unlock` / `reset_pin`
// is refused, so no status, P1, settings or log data leaks before the correct
// passcode is entered.
//
// The passcode is stored in a dedicated NVS namespace, separate from the
// regular settings blob (so `get_settings` can never expose it). It is kept in
// plain text on purpose: the passcode only gates the UI at runtime, the other
// stored credentials (Wi-Fi/MQTT/HA) are already plain text in the settings
// blob, and a 4-6 digit code cannot be protected by hashing anyway.

// Result of a passcode check.
typedef enum {
  PIN_LOCK_OK = 0,        // correct passcode
  PIN_LOCK_WRONG,         // wrong passcode (attempts remain)
  PIN_LOCK_RATE_LIMITED,  // too many attempts; try again later
} pin_lock_result_t;

// Load the stored passcode state. Requires NVS to be initialised first.
void pin_lock_init(void);

// Whether the passcode lock is currently enabled.
bool pin_lock_enabled(void);

// Validate a candidate passcode's shape: 4 to 6 ASCII digits.
bool pin_lock_valid_pin(const char *pin);

// Check a passcode. On success the failed-attempt counter resets. On a wrong
// passcode `*attempts_left` (may be NULL) receives the attempts remaining
// before the next lockout. When rate limited `*retry_after_s` (may be NULL)
// receives the seconds to wait.
pin_lock_result_t pin_lock_verify(const char *pin, int *attempts_left,
                                  int *retry_after_s);

// Enable the lock, replacing any existing passcode. Must pass a valid pin.
void pin_lock_set(const char *pin);

// Disable the lock and forget the stored passcode.
void pin_lock_disable(void);

// Wipe all user data (settings + passcode) from NVS. Does not reboot; the
// caller is responsible for restarting the device afterwards.
void pin_lock_factory_reset(void);

// --- Per-socket authentication ---------------------------------------------
// Sockets are tracked by descriptor. A descriptor that has never been seen is
// treated as locked while the passcode is enabled.

void pin_lock_mark_connect(int fd);
void pin_lock_mark_gone(int fd);
void pin_lock_fd_unlock(int fd);
bool pin_lock_fd_authenticated(int fd);
