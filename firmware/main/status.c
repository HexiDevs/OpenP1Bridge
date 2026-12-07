#include "status.h"

#include <string.h>

#include "app_config.h"
#include "app_mode.h"
#include "espnow_link.h"
#include "jsonrpc.h"
#include "led.h"
#include "mqtt.h"
#include "p1.h"
#include "pin_lock.h"
#include "power_input.h"
#include "websocket.h"
#include "wifi.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Broadcast the status this often, and poll the client list this often to catch
// newly connected clients quickly.
#define STATUS_PUSH_INTERVAL_MS 3000
#define STATUS_PUSH_TICK_MS 500
#define STATUS_MAX_CLIENTS 16
// Upper bound on socket fds, used to remember which clients already got their
// initial snapshot (CONFIG_LWIP_MAX_SOCKETS is well below this).
#define STATUS_MAX_FD 64

cJSON *status_snapshot(void) {
  cJSON *result = cJSON_CreateObject();
  cJSON_AddStringToObject(result, "version", APP_VERSION);
  cJSON_AddNumberToObject(result, "uptime_ms",
                          (double)(esp_timer_get_time() / 1000));

  wifi_status_t wifi = wifi_get_status();
  cJSON *wifi_obj = cJSON_AddObjectToObject(result, "wifi");
  cJSON_AddBoolToObject(wifi_obj, "connected", wifi.connected);
  cJSON_AddBoolToObject(wifi_obj, "ap_mode", wifi.ap_mode);
  cJSON_AddStringToObject(wifi_obj, "ssid", wifi.ssid);
  cJSON_AddStringToObject(wifi_obj, "ip", wifi.ip);
  cJSON_AddNumberToObject(wifi_obj, "rssi", wifi.rssi);

  cJSON *led_obj = cJSON_AddObjectToObject(result, "led");
  cJSON_AddNumberToObject(led_obj, "brightness", led_get_brightness());

  char led_id[32] = {0};
  led_style_t led_style = {0};
  led_priority_t led_prio = 0;
  if (led_get_active(led_id, sizeof(led_id), &led_style, &led_prio)) {
    cJSON_AddStringToObject(led_obj, "state", led_id);
    cJSON_AddStringToObject(led_obj, "pattern",
                            led_pattern_name(led_style.pattern));
    cJSON_AddNumberToObject(led_obj, "priority", led_prio);
    cJSON_AddNumberToObject(led_obj, "r", led_style.r);
    cJSON_AddNumberToObject(led_obj, "g", led_style.g);
    cJSON_AddNumberToObject(led_obj, "b", led_style.b);
  } else {
    cJSON_AddStringToObject(led_obj, "state", "off");
    cJSON_AddStringToObject(led_obj, "pattern", "off");
  }

  espnow_status_t link = espnow_link_get_status();
  int64_t now_ms = esp_timer_get_time() / 1000;
  cJSON *espnow = cJSON_AddObjectToObject(result, "espnow");
  cJSON_AddStringToObject(espnow, "mode", app_mode_name(app_mode_get()));
  cJSON_AddBoolToObject(espnow, "active", link.active);
  cJSON_AddBoolToObject(espnow, "paired", link.paired);
  cJSON_AddBoolToObject(espnow, "pairing", link.pairing);
  cJSON_AddStringToObject(espnow, "role", espnow_role_name(link.role));
  cJSON_AddStringToObject(espnow, "peer", link.peer_str);
  cJSON_AddNumberToObject(espnow, "channel", link.channel);
  cJSON_AddNumberToObject(espnow, "rssi", link.rssi);
  cJSON_AddNumberToObject(espnow, "tx_count", link.tx_count);
  cJSON_AddNumberToObject(espnow, "tx_fail", link.tx_fail);
  cJSON_AddNumberToObject(espnow, "rx_count", link.rx_count);
  double rx_age_ms = -1;
  if (link.last_rx_ms > 0) {
    int64_t age = now_ms - link.last_rx_ms;
    rx_age_ms = age > 0 ? (double)age : 0;
  }
  double tx_age_ms = -1;
  if (link.last_tx_ms > 0) {
    int64_t age = now_ms - link.last_tx_ms;
    tx_age_ms = age > 0 ? (double)age : 0;
  }
  cJSON_AddNumberToObject(espnow, "last_rx_age_ms", rx_age_ms);
  cJSON_AddNumberToObject(espnow, "last_tx_age_ms", tx_age_ms);
  cJSON_AddBoolToObject(espnow, "last_tx_ok", link.last_tx_ok);

  cJSON_AddItemToObject(result, "power_input",
                        power_input_snapshot_json());

  cJSON_AddItemToObject(result, "p1", p1_snapshot_json());

  mqtt_status_t mqtt = mqtt_get_status();
  cJSON *mqtt_obj = cJSON_AddObjectToObject(result, "mqtt");
  cJSON_AddBoolToObject(mqtt_obj, "enabled", mqtt.enabled);
  cJSON_AddBoolToObject(mqtt_obj, "connected", mqtt.connected);
  cJSON_AddBoolToObject(mqtt_obj, "activated", mqtt.activated);
  cJSON_AddStringToObject(mqtt_obj, "broker", mqtt.broker);
  cJSON_AddStringToObject(mqtt_obj, "base_topic", mqtt.base_topic);
  cJSON_AddStringToObject(mqtt_obj, "state", mqtt.state);
  cJSON_AddStringToObject(mqtt_obj, "last_error", mqtt.last_error);
  cJSON_AddBoolToObject(result, "activated", mqtt.activated);

  return result;
}

// Send the current status to one client as a JSON-RPC notification.
static void status_send_to(int fd) {
  cJSON *notification = jsonrpc_notification_new("status", status_snapshot());
  websocket_send_json(fd, notification);
  cJSON_Delete(notification);
}

// Tell a locked client that it must enter the passcode. Sent both as the
// greeting for a freshly connected locked socket and as a periodic heartbeat:
// the webapp treats any frame as proof the link is alive, so this keeps the
// connection from being torn down as "dead" while the UI sits on the lock
// screen.
static void lock_send_to(int fd) {
  cJSON *params = cJSON_CreateObject();
  cJSON_AddBoolToObject(params, "locked", true);
  cJSON *notification = jsonrpc_notification_new("lock", params);
  websocket_send_json(fd, notification);
  cJSON_Delete(notification);
}

static bool fd_is_locked(int fd) {
  return pin_lock_enabled() && !pin_lock_fd_authenticated(fd);
}

static void status_push_task(void *arg) {
  (void)arg;

  // Descriptors seen on the previous tick. A descriptor that newly appears is
  // (re)marked unauthenticated; one that disappears has its auth state dropped
  // so a later reuse cannot inherit an unlock.
  bool seen[STATUS_MAX_FD] = {0};
  // Clients that already received their authenticated status snapshot.
  bool greeted[STATUS_MAX_FD] = {0};
  int elapsed_ms = 0;

  while (1) {
    vTaskDelay(pdMS_TO_TICKS(STATUS_PUSH_TICK_MS));

    // Sample the link quality first so every snapshot below (greeting and
    // periodic broadcast) carries a current RSSI.
    wifi_refresh_rssi();

    int fds[STATUS_MAX_CLIENTS];
    int count = websocket_client_fds(fds, STATUS_MAX_CLIENTS);

    bool present[STATUS_MAX_FD] = {0};
    for (int i = 0; i < count; i++) {
      int fd = fds[i];
      if (fd < 0 || fd >= STATUS_MAX_FD) {
        continue;
      }
      present[fd] = true;
    }

    for (int fd = 0; fd < STATUS_MAX_FD; fd++) {
      if (present[fd] && !seen[fd]) {
        pin_lock_mark_connect(fd);
        greeted[fd] = false;
        if (fd_is_locked(fd)) {
          lock_send_to(fd);
        }
      } else if (!present[fd] && seen[fd]) {
        pin_lock_mark_gone(fd);
        greeted[fd] = false;
      }
    }

    // Greet any authenticated client that has not had its snapshot yet. This
    // also covers a socket that was just unlocked this tick.
    for (int fd = 0; fd < STATUS_MAX_FD; fd++) {
      if (!present[fd] || fd_is_locked(fd) || greeted[fd]) {
        continue;
      }
      status_send_to(fd);
      greeted[fd] = true;
    }

    memcpy(seen, present, sizeof(seen));

    elapsed_ms += STATUS_PUSH_TICK_MS;
    if (elapsed_ms >= STATUS_PUSH_INTERVAL_MS) {
      elapsed_ms = 0;
      websocket_broadcast_event("status", status_snapshot());
      // Keep locked clients' links alive; the broadcast above skips them.
      for (int i = 0; i < count; i++) {
        int fd = fds[i];
        if (fd >= 0 && fd < STATUS_MAX_FD && fd_is_locked(fd)) {
          lock_send_to(fd);
        }
      }
    }
  }
}

void status_push_start(void) {
  xTaskCreate(status_push_task, "status_push", 4096, NULL, 4, NULL);
}
