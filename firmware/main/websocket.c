#include "websocket.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "commands.h"
#include "jsonrpc.h"
#include "pin_lock.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define WS_MAX_CLIENTS 16
#define WS_TX_QUEUE_LEN 8
#define WS_TX_TASK_STACK 4096
#define WS_TX_TASK_PRIO 5

static const char *TAG = APP_LOG_TAG;

static httpd_handle_t s_server = NULL;
static QueueHandle_t s_tx_queue = NULL;

typedef struct {
  char *text;
} ws_tx_msg_t;

// A broadcast message shared by every client it is fanned out to. `refs`
// counts the outstanding async sends; the buffer is freed once they all
// complete.
typedef struct {
  char *text;
  int refs;
} ws_bcast_t;

// Completion callback for a single-client send: release the serialized text.
static void ws_send_done(esp_err_t err, int fd, void *arg) {
  (void)err;
  (void)fd;
  free(arg);
}

// Completion callback for a fan-out send: release the shared buffer once the
// last client's frame has been written.
static void ws_bcast_done(esp_err_t err, int fd, void *arg) {
  (void)err;
  (void)fd;
  ws_bcast_t *bcast = (ws_bcast_t *)arg;
  if (--bcast->refs == 0) {
    free(bcast->text);
    free(bcast);
  }
}

// Drain the broadcast queue and fan a message out to every WebSocket client.
//
// Every send goes through httpd_ws_send_data_async() so it is serialized on
// the HTTP server's work queue. Calling httpd_ws_send_frame_async() directly
// from this (or any other) task would let frames interleave on the shared
// socket with sends from the server/status tasks, corrupting frame boundaries.
static void ws_tx_task(void *arg) {
  ws_tx_msg_t msg;
  while (1) {
    if (xQueueReceive(s_tx_queue, &msg, portMAX_DELAY) != pdTRUE) {
      continue;
    }

    if (s_server) {
      size_t count = WS_MAX_CLIENTS;
      int client_fds[WS_MAX_CLIENTS];
      if (httpd_get_client_list(s_server, &count, client_fds) == ESP_OK) {
        // Collect the eligible clients first so the refcount is known before
        // any frame is queued.
        int targets[WS_MAX_CLIENTS];
        int n = 0;
        for (size_t i = 0; i < count; i++) {
          if (httpd_ws_get_fd_info(s_server, client_fds[i]) ==
                  HTTPD_WS_CLIENT_WEBSOCKET &&
              pin_lock_fd_authenticated(client_fds[i])) {
            targets[n++] = client_fds[i];
          }
        }

        if (n == 0) {
          free(msg.text);
          continue;
        }

        ws_bcast_t *bcast = malloc(sizeof(ws_bcast_t));
        if (!bcast) {
          free(msg.text);
          continue;
        }
        bcast->text = msg.text;
        bcast->refs = n;

        httpd_ws_frame_t frame = {
            .type = HTTPD_WS_TYPE_TEXT,
            .payload = (uint8_t *)bcast->text,
            .len = strlen(bcast->text),
        };
        for (int i = 0; i < n; i++) {
          if (httpd_ws_send_data_async(s_server, targets[i], &frame,
                                       ws_bcast_done, bcast) != ESP_OK) {
            // The callback will not run for a send that failed to queue.
            if (--bcast->refs == 0) {
              free(bcast->text);
              free(bcast);
            }
          }
        }
        continue;
      }
    }

    free(msg.text);
  }
}

static esp_err_t ws_handler(httpd_req_t *req) {
  // The opening HTTP GET is the WebSocket handshake; nothing to read yet.
  if (req->method == HTTP_GET) {
    int fd = httpd_req_to_sockfd(req);
    // A handshake always starts a fresh, unauthenticated session. Marking it
    // here (rather than waiting for the status task to notice a new fd) means
    // a reused descriptor can never inherit the previous socket's unlock.
    pin_lock_mark_connect(fd);
    ESP_LOGI(TAG, "WebSocket client connected (fd=%d)", fd);
    return ESP_OK;
  }

  httpd_ws_frame_t frame = {0};
  esp_err_t ret = httpd_ws_recv_frame(req, &frame, 0);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "recv_frame failed: %s", esp_err_to_name(ret));
    return ret;
  }

  if (frame.type != HTTPD_WS_TYPE_TEXT || frame.len == 0) {
    return ESP_OK;
  }

  char *payload = malloc(frame.len + 1);
  if (!payload) {
    return ESP_ERR_NO_MEM;
  }

  frame.payload = (uint8_t *)payload;
  ret = httpd_ws_recv_frame(req, &frame, frame.len);
  if (ret == ESP_OK) {
    payload[frame.len] = '\0';
    commands_dispatch(httpd_req_to_sockfd(req), payload);
  } else {
    ESP_LOGE(TAG, "recv_frame payload failed: %s", esp_err_to_name(ret));
  }

  free(payload);
  return ret;
}

static const httpd_uri_t ws_uri = {
    .uri = "/ws",
    .method = HTTP_GET,
    .handler = ws_handler,
    .user_ctx = NULL,
    .is_websocket = true,
    .handle_ws_control_frames = false,
};

void websocket_init(void) {
  s_tx_queue = xQueueCreate(WS_TX_QUEUE_LEN, sizeof(ws_tx_msg_t));
  if (!s_tx_queue) {
    ESP_LOGE(TAG, "Failed to create broadcast queue");
    return;
  }
  xTaskCreate(ws_tx_task, "ws_tx", WS_TX_TASK_STACK, NULL, WS_TX_TASK_PRIO,
              NULL);
}

esp_err_t websocket_register(httpd_handle_t server) {
  s_server = server;
  esp_err_t ret = httpd_register_uri_handler(server, &ws_uri);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Failed to register /ws: %s", esp_err_to_name(ret));
  }
  return ret;
}

int websocket_client_fds(int *fds, int max) {
  if (!s_server || !fds || max <= 0) {
    return 0;
  }

  size_t count = (size_t)max;
  if (httpd_get_client_list(s_server, &count, fds) != ESP_OK) {
    return 0;
  }

  int written = 0;
  for (size_t i = 0; i < count; i++) {
    if (httpd_ws_get_fd_info(s_server, fds[i]) == HTTPD_WS_CLIENT_WEBSOCKET) {
      fds[written++] = fds[i];
    }
  }
  return written;
}

esp_err_t websocket_send_json(int fd, const cJSON *msg) {
  if (!s_server || !msg) {
    return ESP_FAIL;
  }

  char *text = cJSON_PrintUnformatted(msg);
  if (!text) {
    return ESP_ERR_NO_MEM;
  }

  httpd_ws_frame_t frame = {
      .type = HTTPD_WS_TYPE_TEXT,
      .payload = (uint8_t *)text,
      .len = strlen(text),
  };
  // Queue on the HTTP server's work queue so this send cannot interleave with
  // frames from other tasks on the same socket. The buffer is released in the
  // completion callback.
  esp_err_t ret =
      httpd_ws_send_data_async(s_server, fd, &frame, ws_send_done, text);
  if (ret != ESP_OK) {
    free(text);
  }
  return ret;
}

void websocket_broadcast_json(const cJSON *msg) {
  if (!s_tx_queue || !msg) {
    return;
  }

  char *text = cJSON_PrintUnformatted(msg);
  if (!text) {
    return;
  }

  ws_tx_msg_t tx = {.text = text};
  if (xQueueSend(s_tx_queue, &tx, 0) != pdTRUE) {
    ESP_LOGW(TAG, "Broadcast queue full, dropping message");
    free(text);
  }
}

void websocket_broadcast_event(const char *method, cJSON *params) {
  cJSON *notification = jsonrpc_notification_new(method, params);
  websocket_broadcast_json(notification);
  cJSON_Delete(notification);
}
