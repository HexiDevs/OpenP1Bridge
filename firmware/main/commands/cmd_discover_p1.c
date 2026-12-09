#include "commands.h"

#include <string.h>
#include <strings.h>

#include "app_config.h"
#include "cJSON.h"
#include "jsonrpc.h"

#include "esp_log.h"
#include "esp_netif.h"
#include "mdns.h"

static const char *TAG = APP_LOG_TAG;

// `discover_p1` — browse mDNS for P1 meters / Home Assistant instances so the
// web UI can offer them in the P1-host picker instead of typing an IP.
//
// HomeWizard P1 meters advertise `_hwenergy._tcp`; Home Assistant advertises
// `_home-assistant._tcp`. Each result is `{name, host, ip, port, url, type}`.

// Find one TXT value by key (case-insensitive) in a browse result, or NULL.
static const char *txt_value(const mdns_result_t *r, const char *key) {
  for (size_t i = 0; i < r->txt_count; i++) {
    if (r->txt[i].key && strcasecmp(r->txt[i].key, key) == 0) {
      return r->txt[i].value;
    }
  }
  return NULL;
}

// Query one service type and append its results to `arr`.
static void discover_service(cJSON *arr, const char *service, const char *proto,
                             const char *type, uint32_t timeout_ms) {
  mdns_result_t *results = NULL;
  esp_err_t err = mdns_query_ptr(service, proto, timeout_ms, 16, &results);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "mDNS query %s.%s failed: %s", service, proto,
             esp_err_to_name(err));
    return;
  }

  for (mdns_result_t *r = results; r; r = r->next) {
    // Prefer an IPv4 address from the browse result; fall back to the hostname.
    char ip[16] = {0};
    for (mdns_ip_addr_t *a = r->addr; a; a = a->next) {
      if (a->addr.type == ESP_IPADDR_TYPE_V4) {
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&a->addr.u_addr.ip4));
        break;
      }
    }

    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "name",
                            r->instance_name ? r->instance_name : "");
    // mDNS hostnames are bare (e.g. "p1meter-3DFA98"); append ".local" so the
    // value is directly usable as a resolvable host.
    char host[96] = {0};
    if (r->hostname) {
      if (strstr(r->hostname, ".local") != NULL) {
        snprintf(host, sizeof(host), "%s", r->hostname);
      } else {
        snprintf(host, sizeof(host), "%s.local", r->hostname);
      }
    }

    // If the browse result had no A record, resolve the hostname to an IPv4 so
    // the web UI can prefill the IP (avoids re-resolving mDNS on every poll).
    if (ip[0] == '\0' && r->hostname) {
      esp_ip4_addr_t addr;
      if (mdns_query_a(r->hostname, 1000, &addr) == ESP_OK) {
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&addr));
      }
    }

    cJSON_AddStringToObject(entry, "host", host);
    cJSON_AddStringToObject(entry, "ip", ip);
    cJSON_AddNumberToObject(entry, "port", r->port);
    // Home Assistant advertises its exact base URL in TXT (`internal_url`, or
    // `base_url` on older versions), including any custom port. Expose it so
    // the web UI can prefill a ready-to-use "http://host:8123" value.
    const char *url = txt_value(r, "internal_url");
    if (!url) {
      url = txt_value(r, "base_url");
    }
    if (url) {
      cJSON_AddStringToObject(entry, "url", url);
    }
    cJSON_AddStringToObject(entry, "type", type);
    cJSON_AddItemToArray(arr, entry);
  }

  mdns_query_results_free(results);
}

void cmd_discover_p1(command_ctx_t *ctx) {
  (void)ctx->params;

  cJSON *arr = cJSON_CreateArray();
  discover_service(arr, "_hwenergy", "_tcp", "homewizard", 1500);
  discover_service(arr, "_home-assistant", "_tcp", "homeassistant", 1500);

  cmd_result(ctx, arr);
}
