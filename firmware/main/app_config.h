#pragma once

// Shared build/application constants used across the firmware modules.

#define APP_NAME "OpenP1Bridge"
// Overridable from CMake for CI/release builds:
//   idf.py -DAPP_VERSION_STRING=1.2.3 build
#ifndef APP_VERSION
#define APP_VERSION "0.1.0"
#endif
#define APP_LOG_TAG "OpenP1Bridge"
#define APP_HOSTNAME_DEFAULT "openp1bridge"

// LittleFS mount point that holds the precompressed SvelteKit build.
#define WWW_BASE_PATH "/www"
