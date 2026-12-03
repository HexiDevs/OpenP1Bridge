#include "storage.h"

#include "app_config.h"

#include "esp_err.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "nvs_flash.h"

static const char *TAG = APP_LOG_TAG;

void nvs_init(void) {
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
      ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    ret = nvs_flash_init();
  }

  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(ret));
  }
}

void storage_init(void) {
  esp_vfs_littlefs_conf_t conf = {
      .base_path = WWW_BASE_PATH,
      .partition_label = "storage",
      .format_if_mount_failed = false,
      .dont_mount = false,
  };

  esp_err_t ret = esp_vfs_littlefs_register(&conf);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Failed to mount LittleFS (%s)", esp_err_to_name(ret));
    return;
  }

  size_t total = 0, used = 0;
  if (esp_littlefs_info("storage", &total, &used) == ESP_OK) {
    ESP_LOGI(TAG, "LittleFS mounted: %u/%u bytes used", (unsigned)used,
             (unsigned)total);
  }
}
