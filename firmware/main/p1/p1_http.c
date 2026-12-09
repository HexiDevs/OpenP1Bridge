#include "p1_http.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "mdns.h"

#define P1_HTTP_MAX_BODY 4096

static const char *TAG = APP_LOG_TAG;

// If `url`'s host ends in ".local", resolve it via mDNS to an IPv4 address and
// rewrite the URL to use that IP. esp_http_client's getaddrinfo() does not
// resolve mDNS names, so this is required for `.local` hosts to work. On
// success the resolved URL is written to `out`; otherwise `url` is copied
// unchanged (so plain IPs and DNS names keep working).
static void resolve_mdns_url(const char *url, char *out, size_t out_len) {
  // Find the host portion: after "://" up to the next '/' or ':'.
  const char *scheme = strstr(url, "://");
  const char *host_start = scheme ? scheme + 3 : url;
  const char *host_end = host_start;
  while (*host_end && *host_end != '/' && *host_end != ':') {
    host_end++;
  }
  size_t host_len = (size_t)(host_end - host_start);

  // Only bother for ".local" names.
  if (host_len < 6 || strncmp(host_end - 6, ".local", 6) != 0) {
    snprintf(out, out_len, "%s", url);
    return;
  }

  char host[96];
  if (host_len >= sizeof(host)) {
    snprintf(out, out_len, "%s", url);
    return;
  }
  memcpy(host, host_start, host_len);
  host[host_len] = '\0';

  // mdns_query_a() wants the bare hostname without the ".local" domain.
  host[host_len - 6] = '\0';

  esp_ip4_addr_t addr;
  if (mdns_query_a(host, 1500, &addr) != ESP_OK) {
    ESP_LOGW(TAG, "mDNS resolve failed for %s.local", host);
    snprintf(out, out_len, "%s", url);
    return;
  }

  char ip[16];
  snprintf(ip, sizeof(ip), IPSTR, IP2STR(&addr));
  ESP_LOGI(TAG, "Resolved %s.local -> %s", host, ip);

  // Rebuild: <prefix><ip><suffix>
  size_t prefix_len = (size_t)(host_start - url);
  snprintf(out, out_len, "%.*s%s%s", (int)prefix_len, url, ip, host_end);
}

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

  char resolved[320];
  resolve_mdns_url(url, resolved, sizeof(resolved));

  esp_http_client_config_t config = {
      .url = resolved,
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

bool p1_http_get_stream(const char *url, const char *bearer_token,
                        p1_http_chunk_fn on_chunk, void *user) {
  if (!url || !url[0] || !on_chunk) {
    return false;
  }

  char resolved[320];
  resolve_mdns_url(url, resolved, sizeof(resolved));

  esp_http_client_config_t config = {
      .url = resolved,
      .method = HTTP_METHOD_GET,
      .timeout_ms = 8000,
      // Force IPv4 (see p1_http_get_json_auth).
      .addr_type = ESP_IPADDR_TYPE_V4,
  };

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    return false;
  }

  esp_http_client_set_header(client, "Connection", "close");
  esp_http_client_set_header(client, "Accept", "application/json");

  char auth[512];
  if (bearer_token && bearer_token[0]) {
    snprintf(auth, sizeof(auth), "Bearer %s", bearer_token);
    esp_http_client_set_header(client, "Authorization", auth);
  }

  bool ok = false;
  char *chunk = NULL;

  if (esp_http_client_open(client, 0) != ESP_OK) {
    goto done;
  }

  esp_http_client_fetch_headers(client);
  if (esp_http_client_get_status_code(client) != 200) {
    ESP_LOGW(TAG, "HTTP GET %s -> %d", url,
             esp_http_client_get_status_code(client));
    goto done;
  }

  chunk = malloc(2048);
  if (!chunk) {
    goto done;
  }

  ok = true;
  while (1) {
    int read = esp_http_client_read(client, chunk, 2048);
    if (read < 0) {
      // Transport error mid-body: report failure even if we already saw bytes.
      ok = false;
      break;
    }
    if (read == 0) {
      break;
    }
    if (!on_chunk(chunk, read, user)) {
      break;
    }
  }

done:
  free(chunk);
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return ok;
}

cJSON *p1_http_post_json(const char *url, const char *body,
                         const char *auth_header) {
  if (!url || !url[0]) {
    return NULL;
  }

  char resolved[320];
  resolve_mdns_url(url, resolved, sizeof(resolved));

  esp_http_client_config_t config = {
      .url = resolved,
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
