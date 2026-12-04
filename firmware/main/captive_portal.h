#pragma once

#include <stdbool.h>
#include <stdint.h>

// Captive portal for the soft access point.
//
// A tiny DNS server answers every A query with the device's AP address so the
// OS of a connected client believes it has a network connection and runs its
// connectivity probe. The HTTP server then redirects those probe requests to
// the device's own web page (see http_server.c), which makes the OS pop up the
// "sign in to network" sheet and open the page automatically.
//
// Both functions require the AP network interface to exist and the Wi-Fi
// driver to be initialised.

// Start the DNS hijack. Idempotent: calling it again while already running only
// refreshes the advertised AP address.
void captive_portal_start(void);

// Stop the DNS hijack (used when leaving AP mode). Safe to call when idle.
void captive_portal_stop(void);

// True while the DNS hijack is active.
bool captive_portal_active(void);

// The AP address advertised to clients, in network byte order. 0 when inactive.
uint32_t captive_portal_ip(void);
