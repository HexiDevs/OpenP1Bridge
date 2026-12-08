#pragma once

// BOOT button behaviour.
//
// Hold for CONFIG_BUTTON_FACTORY_RESET_MS (10 s by default) and release to
// perform a full factory reset: all stored settings, credentials, the passcode
// and the ESP-NOW pairing are erased, then the device reboots.
//
// The status LED intentionally stays off for the first part of the hold, then
// blinks amber, shifts to orange and red while blinking faster, and finally
// locks into the reset phase. The reset only runs on release, so an accidental
// tap never wipes the device.
//
// Pairing is no longer part of the button; start it from the web UI.
//
// Call after NVS and settings are initialised.
void boot_button_init(void);
