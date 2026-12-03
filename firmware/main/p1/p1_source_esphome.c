#include "p1_source.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "settings.h"

#include "esp_log.h"
#include "mqtt_client.h"

// ESPHome / slimmelezer source.
//
// Subscribes to the configured sensor topics on the MQTT broker from settings
// and parses each payload as a number. ESPHome publishes sensor states as plain
// values by default, so `strtod` is enough; a JSON object with a numeric field
// is also accepted. slimmelezer runs ESPHome, so it uses this same plugin.

static const char *TAG = APP_LOG_TAG;

static p1_sink_fn s_sink;
static esp_mqtt_client_handle_t s_client;
static p1_reading_t s_acc;
static char s_power_topic[128];
static char s_gas_topic[128];
static char s_import_topic[128];
static char s_export_topic[128];

static bool parse_value(const char *data, int len, double *out) {
  char buf[64];
  if (len <= 0 || len >= (int)sizeof(buf)) {
    return false;
  }
  memcpy(buf, data, len);
  buf[len] = '\0';

  char *end = NULL;
  double v = strtod(buf, &end);
  if (end != buf) {
    *out = v;
    return true;
  }

  // Fall back to a JSON object with a numeric "value" field.
  cJSON *json = cJSON_Parse(buf);
  if (!json) {
    return false;
  }
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "value");
  bool ok = cJSON_IsNumber(item);
  if (ok) {
    *out = item->valuedouble;
  }
  cJSON_Delete(json);
  return ok;
}

static bool topic_is(const char *topic, int topic_len, const char *expected) {
  return expected[0] && (int)strlen(expected) == topic_len &&
         strncmp(topic, expected, topic_len) == 0;
}

static void mqtt_event_handler(void *args, esp_event_base_t base, int32_t id,
                               void *event_data) {
  (void)args;
  (void)base;

  esp_mqtt_event_handle_t event = event_data;
  switch ((esp_mqtt_event_id_t)id) {
  case MQTT_EVENT_CONNECTED:
    if (s_power_topic[0]) {
      esp_mqtt_client_subscribe(s_client, s_power_topic, 0);
    }
    if (s_gas_topic[0]) {
      esp_mqtt_client_subscribe(s_client, s_gas_topic, 0);
    }
    if (s_import_topic[0]) {
      esp_mqtt_client_subscribe(s_client, s_import_topic, 0);
    }
    if (s_export_topic[0]) {
      esp_mqtt_client_subscribe(s_client, s_export_topic, 0);
    }
    ESP_LOGI(TAG, "MQTT connected, subscribed to ESPHome topics");
    break;

  case MQTT_EVENT_DATA: {
    double v = 0;
    if (!parse_value(event->data, event->data_len, &v)) {
      break;
    }
    if (topic_is(event->topic, event->topic_len, s_power_topic)) {
      s_acc.power_w = v;
    } else if (topic_is(event->topic, event->topic_len, s_gas_topic)) {
      s_acc.gas_m3 = v;
    } else if (topic_is(event->topic, event->topic_len, s_import_topic)) {
      s_acc.energy_import_kwh = v;
    } else if (topic_is(event->topic, event->topic_len, s_export_topic)) {
      s_acc.energy_export_kwh = v;
    } else {
      break;
    }
    s_acc.valid = true;
    if (s_sink) {
      s_sink(&s_acc);
    }
    break;
  }

  case MQTT_EVENT_ERROR:
    ESP_LOGW(TAG, "MQTT error");
    break;

  default:
    break;
  }
}

static bool esphome_start(const cJSON *cfg, p1_sink_fn sink) {
  (void)cfg;
  s_sink = sink;
  memset(&s_acc, 0, sizeof(s_acc));

  const char *broker = settings_get_string("mqttBroker", "");
  if (!broker[0]) {
    ESP_LOGE(TAG, "ESPHome source needs mqttBroker");
    return false;
  }

  snprintf(s_power_topic, sizeof(s_power_topic), "%s",
           settings_get_string("p1PowerTopic", ""));
  snprintf(s_gas_topic, sizeof(s_gas_topic), "%s",
           settings_get_string("p1GasTopic", ""));
  snprintf(s_import_topic, sizeof(s_import_topic), "%s",
           settings_get_string("p1EnergyImportTopic", ""));
  snprintf(s_export_topic, sizeof(s_export_topic), "%s",
           settings_get_string("p1EnergyExportTopic", ""));

  char uri[192];
  if (strncmp(broker, "mqtt://", 7) == 0 || strncmp(broker, "mqtts://", 8) == 0) {
    snprintf(uri, sizeof(uri), "%s", broker);
  } else {
    snprintf(uri, sizeof(uri), "mqtt://%s", broker);
  }

  esp_mqtt_client_config_t config = {
      .broker.address.uri = uri,
  };
  s_client = esp_mqtt_client_init(&config);
  if (!s_client) {
    return false;
  }
  esp_mqtt_client_register_event(s_client, MQTT_EVENT_ANY, mqtt_event_handler,
                                 NULL);
  esp_mqtt_client_start(s_client);
  ESP_LOGI(TAG, "ESPHome MQTT client started (%s)", uri);
  return true;
}

static void esphome_stop(void) {
  if (s_client) {
    esp_mqtt_client_stop(s_client);
    esp_mqtt_client_destroy(s_client);
    s_client = NULL;
  }
}

static const p1_source_t k_esphome = {
    .id = "esphome",
    .label = "ESPHome / slimmelezer (MQTT)",
    .start = esphome_start,
    .stop = esphome_stop,
};

const p1_source_t *p1_source_esphome(void) { return &k_esphome; }
