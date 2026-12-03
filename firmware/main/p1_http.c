#include "p1_http.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"

#include "esp_http_client.h"
#include "esp_log.h"

#define P1_HTTP_MAX_BODY 4096

static const char *TAG = APP_LOG_TAG;

cJSON *p1_http_get_json(const char *url, const char *bearer_token) {
  if (!url || !url[0]) {
    return NULL;
  }

  esp_http_client_config_t config = {
      .url = url,
      .method = HTTP_METHOD_GET,
      .timeout_ms = 4000,
  };

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    return NULL;
  }

  if (bearer_token && bearer_token[0]) {
    char auth[512];
    snprintf(auth, sizeof(auth), "Bearer %s", bearer_token);
    esp_http_client_set_header(client, "Authorization", auth);
  }

  cJSON *json = NULL;
  char *body = NULL;

  if (esp_http_client_open(client, 0) != ESP_OK) {
    goto done;
  }

  esp_http_client_fetch_headers(client);
  if (esp_http_client_get_status_code(client) != 200) {
    ESP_LOGW(TAG, "HTTP GET %s -> %d", url,
             esp_http_client_get_status_code(client));
    goto done;
  }

  body = malloc(P1_HTTP_MAX_BODY);
  if (!body) {
    goto done;
  }

  int total = 0;
  while (total < P1_HTTP_MAX_BODY - 1) {
    int read = esp_http_client_read(client, body + total,
                                    P1_HTTP_MAX_BODY - 1 - total);
    if (read <= 0) {
      break;
    }
    total += read;
  }
  body[total] = '\0';

  json = cJSON_Parse(body);

done:
  free(body);
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return json;
}
