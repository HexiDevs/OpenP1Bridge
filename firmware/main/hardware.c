#include "hardware.h"

#include <stdint.h>
#include <stdio.h>

#include "p1_source_local.h"
#include "settings.h"

#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_idf_version.h"
#include "esp_littlefs.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "sdkconfig.h"

static const char *chip_name(esp_chip_model_t model) {
  switch (model) {
    case CHIP_ESP32:
      return "ESP32";
    case CHIP_ESP32S2:
      return "ESP32-S2";
    case CHIP_ESP32S3:
      return "ESP32-S3";
    case CHIP_ESP32C2:
      return "ESP32-C2";
    case CHIP_ESP32C3:
      return "ESP32-C3";
    case CHIP_ESP32C5:
      return "ESP32-C5";
    case CHIP_ESP32C6:
      return "ESP32-C6";
    case CHIP_ESP32H2:
      return "ESP32-H2";
    case CHIP_ESP32P4:
      return "ESP32-P4";
    default:
      return "ESP32";
  }
}

static void add_partitions(cJSON *result) {
  cJSON *parts = cJSON_AddArrayToObject(result, "partitions");

  esp_partition_iterator_t it =
      esp_partition_find(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, NULL);
  while (it) {
    const esp_partition_t *part = esp_partition_get(it);
    if (part) {
      cJSON *entry = cJSON_CreateObject();
      cJSON_AddStringToObject(entry, "label", part->label);
      cJSON_AddNumberToObject(entry, "size", (double)part->size);
      cJSON_AddItemToArray(parts, entry);
    }
    // Reaching the end releases the iterator automatically.
    it = esp_partition_next(it);
  }
}

static void add_storage(cJSON *result) {
  cJSON *storage = cJSON_AddObjectToObject(result, "storage");
  cJSON_AddStringToObject(storage, "type", "LittleFS");

  const esp_partition_t *part = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS, "storage");
  if (!part) {
    cJSON_AddStringToObject(storage, "label", "storage");
    cJSON_AddNumberToObject(storage, "size", 0);
    cJSON_AddNumberToObject(storage, "used", -1);
    return;
  }

  cJSON_AddStringToObject(storage, "label", part->label);
  cJSON_AddNumberToObject(storage, "size", (double)part->size);

  size_t total = 0;
  size_t used = 0;
  if (esp_littlefs_info(part->label, &total, &used) == ESP_OK) {
    cJSON_AddNumberToObject(storage, "used", (double)used);
    if (total > 0) {
      cJSON_AddNumberToObject(storage, "total", (double)total);
    }
  } else {
    cJSON_AddNumberToObject(storage, "used", -1);
  }
}

cJSON *hardware_snapshot(void) {
  cJSON *result = cJSON_CreateObject();

  esp_chip_info_t chip;
  esp_chip_info(&chip);
  cJSON_AddStringToObject(result, "chip", chip_name(chip.model));
  cJSON_AddNumberToObject(result, "cores", chip.cores);
  cJSON_AddNumberToObject(result, "revision", chip.revision);

  uint8_t mac[6] = {0};
  char mac_str[18] = "";
  if (esp_read_mac(mac, ESP_MAC_BASE) == ESP_OK) {
    snprintf(mac_str, sizeof(mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  }
  cJSON_AddStringToObject(result, "mac", mac_str);

  uint32_t flash_size = 0;
  if (esp_flash_get_physical_size(NULL, &flash_size) == ESP_OK) {
    cJSON_AddNumberToObject(result, "flash_mb",
                            (double)flash_size / (1024.0 * 1024.0));
  } else {
    cJSON_AddNumberToObject(result, "flash_mb", 0);
  }

  cJSON_AddStringToObject(result, "framework", esp_get_idf_version());

  add_partitions(result);

  const esp_partition_t *running = esp_ota_get_running_partition();
  cJSON_AddStringToObject(result, "running_partition",
                          running && running->label[0] ? running->label : "");

  add_storage(result);

  cJSON *led = cJSON_AddObjectToObject(result, "led");
  cJSON_AddNumberToObject(led, "gpio", CONFIG_LED_GPIO);
  cJSON_AddNumberToObject(led, "count", CONFIG_LED_COUNT);

  int baud = settings_get_int("baudRate", P1_LOCAL_DEFAULT_BAUD);
  if (baud <= 0) {
    baud = P1_LOCAL_DEFAULT_BAUD;
  }

  cJSON *p1 = cJSON_AddObjectToObject(result, "p1");
  cJSON_AddNumberToObject(p1, "uart", P1_LOCAL_UART_PORT);
  cJSON_AddNumberToObject(p1, "rx_gpio", P1_LOCAL_RX_GPIO);
  cJSON_AddNumberToObject(p1, "baud", baud);
  cJSON_AddStringToObject(p1, "protocol", P1_LOCAL_PROTOCOL);

  cJSON *rs485 = cJSON_AddObjectToObject(result, "rs485");
#if CONFIG_RS485_ENABLED
  cJSON_AddBoolToObject(rs485, "enabled", true);
  cJSON_AddNumberToObject(rs485, "uart", CONFIG_RS485_UART_PORT);
  cJSON_AddNumberToObject(rs485, "tx_gpio", CONFIG_RS485_TX_GPIO);
  cJSON_AddNumberToObject(rs485, "rx_gpio", CONFIG_RS485_RX_GPIO);
  cJSON_AddNumberToObject(rs485, "con_gpio", CONFIG_RS485_CON_GPIO);
#else
  cJSON_AddBoolToObject(rs485, "enabled", false);
#endif

  return result;
}