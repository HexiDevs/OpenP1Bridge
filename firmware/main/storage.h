#pragma once

// Persistent storage: NVS (settings blob) and LittleFS (web UI).

// Initialise NVS. Erases and retries when the flash NVS layout is unusable.
void nvs_init(void);

// Mount the LittleFS partition that contains the web app at WWW_BASE_PATH.
void storage_init(void);
