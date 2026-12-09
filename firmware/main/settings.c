#include "settings.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"

#include "esp_log.h"
#include "esp_mac.h"
#include "nvs.h"
#include "sdkconfig.h"

#define NVS_NAMESPACE "settings"
#define NVS_KEY "blob"

static const char *TAG = APP_LOG_TAG;

static cJSON *s_active = NULL;
static cJSON *s_pending = NULL;

// Default setup-AP name: "OpenP1Bridge-" + 4 hex chars derived from the MAC, so
// every device has a stable, unique name without storing anything up front.
static void default_ap_ssid(char *out, size_t len) {
  uint8_t mac[6] = {0};
  if (esp_read_mac(mac, ESP_MAC_BASE) == ESP_OK) {
    snprintf(out, len, "%s-%02X%02X", APP_NAME, mac[4], mac[5]);
  } else {
    snprintf(out, len, "%s", APP_NAME);
  }
}

// Built-in defaults. Mirrors the webapp's EditableSettings so unsupported keys
// are still stored and round-tripped until the firmware starts acting on them.
static cJSON *build_defaults(void) {
  char ap_ssid[40];
  default_ap_ssid(ap_ssid, sizeof(ap_ssid));

  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "name", APP_NAME);
  cJSON_AddStringToObject(o, "hostname", APP_HOSTNAME_DEFAULT);
  cJSON_AddStringToObject(o, "wifiSsid", CONFIG_WIFI_SSID);
  cJSON_AddStringToObject(o, "wifiPassword", CONFIG_WIFI_PASSWORD);
  cJSON_AddBoolToObject(o, "apMode", false);
  cJSON_AddStringToObject(o, "apSsid", ap_ssid);
  cJSON_AddStringToObject(o, "apPassword", "");
  cJSON_AddStringToObject(o, "ipMode", "dhcp");
  cJSON_AddStringToObject(o, "ipAddress", "");
  cJSON_AddStringToObject(o, "mqttBroker", "");
  cJSON_AddBoolToObject(o, "mqttEnabled", false);
  cJSON_AddStringToObject(o, "mqttUsername", "");
  cJSON_AddStringToObject(o, "mqttPassword", "");
  cJSON_AddStringToObject(o, "mqttBaseTopic", "p1bridge");
  cJSON_AddBoolToObject(o, "mqttHomeAssistant", true);
  cJSON_AddNumberToObject(o, "watchdogSec", 5);
  cJSON_AddNumberToObject(o, "ledBrightness", 30);
  cJSON_AddNumberToObject(o, "sunspecId", 2);
  cJSON_AddStringToObject(o, "sunspecType", "solaredge");
  cJSON_AddStringToObject(o, "sunspecPhases", "auto");
#ifdef CONFIG_RS485_BAUD
  cJSON_AddNumberToObject(o, "sunspecBaud", CONFIG_RS485_BAUD);
#else
  cJSON_AddNumberToObject(o, "sunspecBaud", 9600);
#endif
  cJSON_AddStringToObject(o, "sunspecParity", "none");
  cJSON_AddNumberToObject(o, "baudRate", 115200);
  // Detached ESP-NOW link. The role is auto-detected and the channel is an
  // internal default; the peer/key are filled in by the pairing handshake.
  cJSON_AddNumberToObject(o, "espnowChannel", 1);
  cJSON_AddBoolToObject(o, "espnowLr", false);
  cJSON_AddStringToObject(o, "espnowPeer", "");
  cJSON_AddStringToObject(o, "espnowKey", "");
  // UI passcode. Kept in the settings blob (staged like everything else) and
  // redacted on read; the lock only takes effect after a restart.
  cJSON_AddBoolToObject(o, "pinEnabled", false);
  cJSON_AddStringToObject(o, "pin", "");
  cJSON_AddStringToObject(o, "p1Source", "local");
  cJSON_AddStringToObject(o, "p1Host", "");
  cJSON_AddStringToObject(o, "p1Token", "");
  // HA entity fields are arrays; the source sums the values per field.
  cJSON *power_entities = cJSON_AddArrayToObject(o, "p1PowerEntity");
  cJSON_AddItemToArray(power_entities, cJSON_CreateString("sensor.p1_power"));
  cJSON *gas_entities = cJSON_AddArrayToObject(o, "p1GasEntity");
  cJSON_AddItemToArray(gas_entities, cJSON_CreateString("sensor.p1_gas"));
  cJSON_AddArrayToObject(o, "p1EnergyImportEntity");
  cJSON_AddArrayToObject(o, "p1EnergyExportEntity");
  cJSON_AddStringToObject(o, "p1PowerTopic", "esphome/p1/sensor/power/state");
  cJSON_AddStringToObject(o, "p1GasTopic", "");
  cJSON_AddStringToObject(o, "p1EnergyImportTopic", "");
  cJSON_AddStringToObject(o, "p1EnergyExportTopic", "");
  return o;
}

// Keys whose values are secrets. `get_settings` redacts them to a
// present/absent boolean, so the web UI can render "set / not set" without the
// device ever handing a credential back over the socket. `set_settings` still
// accepts the real (string) values, since that is how they are written.
static const char *k_secret_keys[] = {
    "wifiPassword", "apPassword", "mqttPassword",
    "p1Token", "espnowKey", "pin",
};

static bool is_secret_key(const char *key) {
  size_t count = sizeof(k_secret_keys) / sizeof(k_secret_keys[0]);
  for (size_t i = 0; i < count; i++) {
    if (strcmp(key, k_secret_keys[i]) == 0) {
      return true;
    }
  }
  return false;
}

// Duplicate `src`, replacing every secret value with a boolean: true when a
// non-empty string is stored, false otherwise.
static cJSON *redacted_duplicate(const cJSON *src) {
  cJSON *out = cJSON_CreateObject();
  if (!out || !cJSON_IsObject(src)) {
    return out;
  }
  const cJSON *item = NULL;
  cJSON_ArrayForEach(item, src) {
    if (!item->string) {
      continue;
    }
    if (is_secret_key(item->string)) {
      bool set = cJSON_IsString(item) && item->valuestring &&
                 item->valuestring[0] != '\0';
      cJSON_AddBoolToObject(out, item->string, set);
    } else {
      cJSON_AddItemToObject(out, item->string, cJSON_Duplicate(item, true));
    }
  }
  return out;
}

// Overlay every top-level key of `patch` onto `target` (wholesale replace).
static void merge_object(cJSON *target, const cJSON *patch) {
  if (!cJSON_IsObject(target) || !cJSON_IsObject(patch)) {
    return;
  }

  const cJSON *item = NULL;
  cJSON_ArrayForEach(item, patch) {
    if (!item->string) {
      continue;
    }
    cJSON *dup = cJSON_Duplicate(item, true);
    if (!dup) {
      continue;
    }
    if (cJSON_GetObjectItemCaseSensitive(target, item->string)) {
      cJSON_ReplaceItemInObjectCaseSensitive(target, item->string, dup);
    } else {
      cJSON_AddItemToObject(target, item->string, dup);
    }
  }
}

static cJSON *load_from_nvs(void) {
  nvs_handle_t handle;
  if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
    return NULL;
  }

  size_t len = 0;
  if (nvs_get_str(handle, NVS_KEY, NULL, &len) != ESP_OK || len == 0) {
    nvs_close(handle);
    return NULL;
  }

  char *buf = malloc(len);
  if (!buf) {
    nvs_close(handle);
    return NULL;
  }

  esp_err_t err = nvs_get_str(handle, NVS_KEY, buf, &len);
  nvs_close(handle);
  if (err != ESP_OK) {
    free(buf);
    return NULL;
  }

  cJSON *parsed = cJSON_Parse(buf);
  free(buf);
  return parsed;
}

static bool save_to_nvs(const cJSON *obj) {
  nvs_handle_t handle;
  if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
    ESP_LOGE(TAG, "Failed to open NVS namespace '%s'", NVS_NAMESPACE);
    return false;
  }

  char *text = cJSON_PrintUnformatted(obj);
  if (!text) {
    nvs_close(handle);
    return false;
  }

  esp_err_t err = nvs_set_str(handle, NVS_KEY, text);
  free(text);
  if (err == ESP_OK) {
    err = nvs_commit(handle);
  }
  nvs_close(handle);

  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to save settings: %s", esp_err_to_name(err));
    return false;
  }
  return true;
}

void settings_init(void) {
  cJSON *active = build_defaults();

  cJSON *loaded = load_from_nvs();
  if (loaded && cJSON_IsObject(loaded)) {
    merge_object(active, loaded);
    ESP_LOGI(TAG, "Settings loaded from NVS");
  } else {
    ESP_LOGI(TAG, "No saved settings, using defaults");
  }
  cJSON_Delete(loaded);

  if (s_active) {
    cJSON_Delete(s_active);
  }
  if (s_pending) {
    cJSON_Delete(s_pending);
  }

  s_active = active;
  s_pending = cJSON_CreateObject();
}

const cJSON *settings_get_active(void) { return s_active; }
const cJSON *settings_get_pending(void) { return s_pending; }

bool settings_has_pending(void) {
  return s_pending && cJSON_GetArraySize(s_pending) > 0;
}

void settings_set_pending(const cJSON *patch) {
  if (!s_pending) {
    return;
  }
  merge_object(s_pending, patch);
}

bool settings_commit_and_save(void) {
  if (!settings_has_pending()) {
    return true;
  }

  merge_object(s_active, s_pending);
  if (!save_to_nvs(s_active)) {
    return false;
  }

  cJSON_Delete(s_pending);
  s_pending = cJSON_CreateObject();
  return true;
}

void settings_erase_all(void) {
  nvs_handle_t handle;
  if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
    return;
  }
  nvs_erase_all(handle);
  nvs_commit(handle);
  nvs_close(handle);
}

cJSON *settings_state_json(void) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddItemToObject(o, "active", redacted_duplicate(s_active));
  cJSON_AddItemToObject(o, "pending", redacted_duplicate(s_pending));
  cJSON_AddBoolToObject(o, "has_pending", settings_has_pending());
  return o;
}

const char *settings_get_string(const char *key, const char *fallback) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(s_active, key);
  if (cJSON_IsString(item) && item->valuestring) {
    return item->valuestring;
  }
  return fallback;
}

int settings_get_int(const char *key, int fallback) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(s_active, key);
  if (cJSON_IsNumber(item)) {
    return (int)item->valuedouble;
  }
  return fallback;
}

bool settings_get_bool(const char *key, bool fallback) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(s_active, key);
  if (cJSON_IsBool(item)) {
    return cJSON_IsTrue(item) != 0;
  }
  return fallback;
}
