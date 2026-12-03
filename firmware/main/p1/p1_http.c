#include "p1_http.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"

#define P1_HTTP_MAX_BODY 4096

static const char *TAG = APP_LOG_TAG;

cJSON *p1_http_get_json(const char *url, const char *bearer_token) {
  char auth[512];
  if (bearer_token && bearer_token[0]) {
    snprintf(auth, sizeof(auth), "Bearer %s", bearer_token);
    return p1_http_get_json_auth(url, auth);
  }
  return p1_http_get_json_auth(url, NULL);
}

cJSON *p1_http_get_json_auth(const char *url, const char *auth_header) {
  if (!url || !url[0]) {
    return NULL;
  }

  esp_http_client_config_t config = {
      .url = url,
      .method = HTTP_METHOD_GET,
      .timeout_ms = 4000,
      // Force IPv4. With IPv6 enabled in lwIP the client otherwise tries the
      // meter's (unroutable) IPv6 address first and the connect hangs until
      // select() times out, never falling back to IPv4.
      .addr_type = ESP_IPADDR_TYPE_V4,
  };

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    return NULL;
  }

  // The HomeWizard meter resets connections that use HTTP/1.1 keep-alive
  // semantics. Ask for a one-shot connection and no keep-alive.
  esp_http_client_set_header(client, "Connection", "close");
  esp_http_client_set_header(client, "Accept", "application/json");

  if (auth_header && auth_header[0]) {
    esp_http_client_set_header(client, "Authorization", auth_header);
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

cJSON *p1_http_post_json(const char *url, const char *body,
                         const char *auth_header) {
  if (!url || !url[0]) {
    return NULL;
  }

  esp_http_client_config_t config = {
      .url = url,
      .method = HTTP_METHOD_POST,
      .timeout_ms = 4000,
      // Force IPv4 (see p1_http_get_json_auth).
      .addr_type = ESP_IPADDR_TYPE_V4,
  };

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    return NULL;
  }

  esp_http_client_set_header(client, "Content-Type", "application/json");
  esp_http_client_set_header(client, "Connection", "close");
  esp_http_client_set_header(client, "Accept", "application/json");
  if (auth_header && auth_header[0]) {
    esp_http_client_set_header(client, "Authorization", auth_header);
  }

  cJSON *json = NULL;
  char *resp = NULL;
  const char *payload = body ? body : "";

  if (esp_http_client_open(client, (int)strlen(payload)) != ESP_OK) {
    goto done;
  }
  if (esp_http_client_write(client, payload, (int)strlen(payload)) < 0) {
    goto done;
  }

  esp_http_client_fetch_headers(client);
  if (esp_http_client_get_status_code(client) != 200) {
    ESP_LOGW(TAG, "HTTP POST %s -> %d", url,
             esp_http_client_get_status_code(client));
    goto done;
  }

  resp = malloc(P1_HTTP_MAX_BODY);
  if (!resp) {
    goto done;
  }

  int total = 0;
  while (total < P1_HTTP_MAX_BODY - 1) {
    int read = esp_http_client_read(client, resp + total,
                                    P1_HTTP_MAX_BODY - 1 - total);
    if (read <= 0) {
      break;
    }
    total += read;
  }
  resp[total] = '\0';

  json = cJSON_Parse(resp);

done:
  free(resp);
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return json;
}
