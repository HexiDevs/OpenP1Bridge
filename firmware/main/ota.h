#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "esp_http_server.h"

// OTA update support.
//
// A single uploadable file (`openp1bridge-ota.bin`) carries both the firmware
// app image and the LittleFS web-asset image. Layout (little-endian):
//
//   offset  size  field
//   0       4     magic "OP1B"
//   4       2     format version (currently 1)
//   6       2     reserved (0)
//   8       4     app_len   (bytes of the app image that follows the header)
//   12      4     fs_len    (bytes of the LittleFS image)
//   16      app_len   app image (ESP-IDF app .bin, flashed to the OTA slot)
//   16+app_len fs_len LittleFS image (flashed to the `storage` partition)
//
// The app is written to the inactive OTA slot first (rollback-safe). Only once
// the whole file has been received and validated is the boot partition switched
// and the device restarted. If anything fails before that point the device
// keeps running the current firmware.

// Register the `POST /api/ota` handler on the given server.
esp_err_t ota_register(httpd_handle_t server);

// True while an upload is in progress (used to suppress other flash writes).
bool ota_in_progress(void);
