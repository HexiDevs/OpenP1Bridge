#pragma once

#include <stdbool.h>

// Optional passcode lock for the web UI.
// --------------------------------------
// When enabled, every WebSocket connection starts unauthenticated: it receives
// no status/settings data and every command except `unlock`, `locked` and
// `ping` is refused, so nothing leaks before the correct passcode is entered.
// A factory reset requires an unlocked socket; the physical BOOT button is the
// recovery path for a forgotten passcode.
//
// The passcode lives in the settings blob as the `pin` key (staged like every
// other setting, so a change only takes effect after a restart) with the
// `pinEnabled` flag next to it. `get_settings` redacts `pin`, so it is never
// handed back over the socket. It is kept in plain text on purpose: the
// passcode only gates the UI at runtime, the other stored credentials
// (Wi-Fi/MQTT/HA) are already plain text in the same blob, and a 4-6 digit code
// cannot be protected by hashing anyway.

// Result of a passcode check.
typedef enum {
  PIN_LOCK_OK = 0,        // correct passcode
  PIN_LOCK_WRONG,         // wrong passcode (attempts remain)
  PIN_LOCK_RATE_LIMITED,  // too many attempts; try again later
} pin_lock_result_t;

// Load the passcode state from the active settings. Requires settings_init()
// to have run, and the settings to have been committed (i.e. after a restart).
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

// Seconds remaining of the current lockout, or -1 when a passcode may be tried
// right now. Used to report the rate-limit state without attempting a verify.
int pin_lock_retry_after_s(void);

// --- Per-socket authentication ---------------------------------------------
// Sockets are tracked by descriptor. A descriptor that has never been seen is
// treated as locked while the passcode is enabled.

void pin_lock_mark_connect(int fd);
void pin_lock_mark_gone(int fd);
void pin_lock_fd_unlock(int fd);
bool pin_lock_fd_authenticated(int fd);
