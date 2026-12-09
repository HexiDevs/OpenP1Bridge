#include "mqtt.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "p1.h"
#include "settings.h"
#include "sunspec.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_client.h"

// Publish every settable value this often so status/power stay fresh and
// retained values survive a reconnect.
#define MQTT_PUBLISH_INTERVAL_MS 1000

static const char *TAG = APP_LOG_TAG;

static esp_mqtt_client_handle_t s_client;
static bool s_started;
static bool s_enabled;
static bool s_connected;
// TODO: this activation flag is MQTT-local, but it is really the bridge's
// central "enabled" state (also toggled from the web UI via set_activated).
// It now gates P1 polling, SunSpec/Modbus and MQTT data publishing.
static bool s_activated = true;

static char s_base_topic[64] = "p1bridge";
static char s_broker[128];
static char s_uri[192];
static char s_username[64];
static char s_password[64];
static char s_will_topic[96];
static char s_last_error[64];

// Home Assistant discovery is published by mqtt_discovery.c.
void mqtt_discovery_publish(const char *base_topic);

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

// Recompute the bridge state: disabled when deactivated, p1Error when no fresh
// P1 reading within the watchdog, running otherwise.
static void mqtt_refresh_state(char *out, size_t len) {
  if (!s_activated) {
    snprintf(out, len, "disabled");
    return;
  }

  p1_reading_t r = p1_get_reading();
  int watchdog = settings_get_int("watchdogSec", 5);
  bool fresh = false;
  if (r.valid) {
    int64_t age_ms = esp_timer_get_time() / 1000 - r.last_update_ms;
    fresh = age_ms >= 0 && age_ms <= (int64_t)watchdog * 1000;
  }
  snprintf(out, len, fresh ? "running" : "p1Error");
}

const char *mqtt_state(void) {
  static char state[16];
  mqtt_refresh_state(state, sizeof(state));
  return state;
}

// ---------------------------------------------------------------------------
// Publishing
// ---------------------------------------------------------------------------

static void build_topic(const char *suffix, char *out, size_t len) {
  snprintf(out, len, "%s/%s", s_base_topic, suffix);
}

static int format_value(const mqtt_setter_t *setter, char *buf, size_t len,
                        const mqtt_value_t *value) {
  if (setter->format) {
    return setter->format(buf, len, value);
  }
  switch (value->kind) {
  case MQTT_VALUE_DOUBLE:
    return snprintf(buf, len, "%.6g", value->number);
  case MQTT_VALUE_BOOL:
    return snprintf(buf, len, "%s", value->boolean ? "true" : "false");
  case MQTT_VALUE_STRING:
  default:
    return snprintf(buf, len, "%s", value->string ? value->string : "");
  }
}

static void publish_value(const mqtt_setter_t *setter,
                          const mqtt_value_t *value) {
  if (!s_client || !s_connected || !setter) {
    return;
  }
  char payload[96];
  format_value(setter, payload, sizeof(payload), value);

  char topic[160];
  build_topic(setter->suffix, topic, sizeof(topic));
  esp_mqtt_client_publish(s_client, topic, payload, 0, 0, setter->retain ? 1 : 0);
}

// Read a setter's current value and publish it (used on connect and each poll).
static void publish_setter(const mqtt_setter_t *setter) {
  if (!setter || !setter->read) {
    return;
  }
  // While the bridge is disabled, only the state itself is published. This
  // stops the MQTT data polling loop without hiding the enabled/disabled state.
  if (!s_activated && strcmp(setter->id, "status") != 0 &&
      strcmp(setter->id, "activated") != 0) {
    return;
  }
  mqtt_value_t value = {0};
  if (setter->read(&value)) {
    publish_value(setter, &value);
  }
}

void mqtt_publish_raw(const char *suffix, const char *payload, bool retain) {
  if (!s_client || !s_connected || !suffix || !payload) {
    return;
  }
  char topic[160];
  build_topic(suffix, topic, sizeof(topic));
  esp_mqtt_client_publish(s_client, topic, payload, 0, 0, retain ? 1 : 0);
}

void mqtt_publish_topic(const char *topic, const char *payload, bool retain) {
  if (!s_client || !s_connected || !topic || !payload) {
    return;
  }
  esp_mqtt_client_publish(s_client, topic, payload, 0, 0, retain ? 1 : 0);
}

void mqtt_set_double(const char *id, double value) {
  mqtt_value_t v = {.kind = MQTT_VALUE_DOUBLE, .number = value};
  publish_value(mqtt_setter_by_id(id), &v);
}

void mqtt_set_bool(const char *id, bool value) {
  mqtt_value_t v = {.kind = MQTT_VALUE_BOOL, .boolean = value};
  publish_value(mqtt_setter_by_id(id), &v);
}

void mqtt_set_str(const char *id, const char *value) {
  mqtt_value_t v = {.kind = MQTT_VALUE_STRING, .string = value};
  publish_value(mqtt_setter_by_id(id), &v);
}

// ---------------------------------------------------------------------------
// Activation
// ---------------------------------------------------------------------------

bool mqtt_is_activated(void) { return s_activated; }

void mqtt_set_activated(bool activated) {
  if (s_activated == activated) {
    return;
  }
  s_activated = activated;
  ESP_LOGI(TAG, "Bridge %s", activated ? "activated" : "disabled");

  p1_set_enabled(activated);
  sunspec_set_enabled(activated);

  // Reflect the change right away; the periodic poll keeps it fresh after.
  publish_setter(mqtt_setter_by_id("status"));
  publish_setter(mqtt_setter_by_id("activated"));
}

// ---------------------------------------------------------------------------
// Inbound dispatch
// ---------------------------------------------------------------------------

// Compare the incoming (base-prefixed) topic against a handler suffix.
static void dispatch_message(const char *topic, int topic_len, const char *data,
                             int data_len) {
  size_t base_len = strlen(s_base_topic);
  if ((size_t)topic_len <= base_len || topic[base_len] != '/') {
    return;
  }
  const char *suffix = topic + base_len + 1;
  int suffix_len = topic_len - (int)base_len - 1;

  for (int i = 0; i < mqtt_handler_count(); i++) {
    const mqtt_handler_t *handler = mqtt_handler_at(i);
    if (!handler || !handler->on_message || !handler->suffix) {
      continue;
    }
    if ((int)strlen(handler->suffix) == suffix_len &&
        strncmp(suffix, handler->suffix, suffix_len) == 0) {
      handler->on_message(data, data_len);
      return;
    }
  }
}

static void mqtt_event_handler(void *args, esp_event_base_t base, int32_t id,
                               void *event_data) {
  (void)args;
  (void)base;
  esp_mqtt_event_handle_t event = event_data;

  switch ((esp_mqtt_event_id_t)id) {
  case MQTT_EVENT_CONNECTED:
    s_connected = true;
    s_last_error[0] = '\0';
    ESP_LOGI(TAG, "Connected to %s", s_broker);

    for (int i = 0; i < mqtt_handler_count(); i++) {
      const mqtt_handler_t *handler = mqtt_handler_at(i);
      if (!handler || !handler->suffix) {
        continue;
      }
      char topic[160];
      build_topic(handler->suffix, topic, sizeof(topic));
      esp_mqtt_client_subscribe(s_client, topic, 0);
    }

    if (settings_get_bool("mqttHomeAssistant", true)) {
      mqtt_discovery_publish(s_base_topic);
    }

    // Republish every pollable value so retained state survives reconnects.
    for (int i = 0; i < mqtt_setter_count(); i++) {
      publish_setter(mqtt_setter_at(i));
    }
    break;

  case MQTT_EVENT_DISCONNECTED:
    if (s_connected) {
      ESP_LOGW(TAG, "Disconnected from %s", s_broker);
    }
    s_connected = false;
    break;

  case MQTT_EVENT_DATA:
    dispatch_message(event->topic, event->topic_len, event->data,
                     event->data_len);
    break;

  case MQTT_EVENT_ERROR:
    s_connected = false;
    if (event->error_handle &&
        event->error_handle->error_type ==
            MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
      snprintf(s_last_error, sizeof(s_last_error), "connection refused (%d)",
               event->error_handle->connect_return_code);
      ESP_LOGW(TAG, "MQTT error: %s", s_last_error);
    } else {
      snprintf(s_last_error, sizeof(s_last_error), "connection error");
      ESP_LOGW(TAG, "MQTT error");
    }
    break;

  default:
    break;
  }
}

// ---------------------------------------------------------------------------
// Poll task
// ---------------------------------------------------------------------------

static void mqtt_poll_task(void *arg) {
  (void)arg;
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(MQTT_PUBLISH_INTERVAL_MS));
    if (!s_connected || !s_activated) {
      continue;
    }
    for (int i = 0; i < mqtt_setter_count(); i++) {
      publish_setter(mqtt_setter_at(i));
    }
  }
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

static void build_uri(const char *broker, char *out, size_t len) {
  if (strncmp(broker, "mqtt://", 7) == 0 || strncmp(broker, "mqtts://", 8) == 0) {
    snprintf(out, len, "%s", broker);
  } else {
    snprintf(out, len, "mqtt://%s", broker);
  }
}

// Copy the base topic, trimming trailing slashes so `<base>/<suffix>` never
// doubles up.
static void build_base_topic(const char *configured) {
  snprintf(s_base_topic, sizeof(s_base_topic), "%s",
           configured[0] ? configured : "p1bridge");
  size_t len = strlen(s_base_topic);
  while (len > 1 && s_base_topic[len - 1] == '/') {
    s_base_topic[--len] = '\0';
  }
}

void mqtt_start(void) {
  if (s_started) {
    return;
  }
  s_enabled = settings_get_bool("mqttEnabled", false);
  if (!s_enabled) {
    ESP_LOGI(TAG, "MQTT disabled");
    return;
  }

  const char *broker = settings_get_string("mqttBroker", "");
  if (!broker[0]) {
    ESP_LOGW(TAG, "MQTT enabled but no broker configured");
    return;
  }
  snprintf(s_broker, sizeof(s_broker), "%s", broker);
  build_uri(s_broker, s_uri, sizeof(s_uri));
  build_base_topic(settings_get_string("mqttBaseTopic", "p1bridge"));
  build_topic("status", s_will_topic, sizeof(s_will_topic));

  const char *user = settings_get_string("mqttUsername", "");
  const char *pass = settings_get_string("mqttPassword", "");
  snprintf(s_username, sizeof(s_username), "%s", user);
  snprintf(s_password, sizeof(s_password), "%s", pass);

  esp_mqtt_client_config_t config = {
      .broker.address.uri = s_uri,
      .credentials.username = s_username[0] ? s_username : NULL,
      .credentials.authentication.password = s_password[0] ? s_password : NULL,
      .session.last_will =
          {
              .topic = s_will_topic,
              .msg = "offline",
              .msg_len = 7,
              .qos = 0,
              .retain = 1,
          },
  };

  s_client = esp_mqtt_client_init(&config);
  if (!s_client) {
    ESP_LOGE(TAG, "Failed to initialise MQTT client");
    return;
  }
  esp_mqtt_client_register_event(s_client, MQTT_EVENT_ANY, mqtt_event_handler,
                                 NULL);
  if (esp_mqtt_client_start(s_client) != ESP_OK) {
    ESP_LOGE(TAG, "Failed to start MQTT client");
    esp_mqtt_client_destroy(s_client);
    s_client = NULL;
    return;
  }

  s_started = true;
  ESP_LOGI(TAG, "MQTT client started (%s, base '%s')", s_uri, s_base_topic);
  xTaskCreate(mqtt_poll_task, "mqtt_poll", 4096, NULL, 4, NULL);
}

mqtt_status_t mqtt_get_status(void) {
  mqtt_status_t status = {0};
  status.enabled = s_enabled;
  status.connected = s_connected;
  status.activated = s_activated;
  snprintf(status.broker, sizeof(status.broker), "%s", s_broker);
  snprintf(status.base_topic, sizeof(status.base_topic), "%s", s_base_topic);
  mqtt_refresh_state(status.state, sizeof(status.state));
  snprintf(status.last_error, sizeof(status.last_error), "%s", s_last_error);
  return status;
}
