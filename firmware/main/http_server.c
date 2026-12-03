#include "http_server.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "app_config.h"
#include "ota.h"
#include "settings.h"
#include "websocket.h"
#include "wifi.h"

#include "esp_log.h"

#define HTTP_CHUNK_SIZE 1024

static const char *TAG = APP_LOG_TAG;

static httpd_handle_t s_server = NULL;

// Send a 302 pointing the client at the device's own page. Used to turn the
// OS captive-portal probes (and any other host reached while in AP mode) into
// an automatic redirect to the web UI.
static esp_err_t captive_redirect(httpd_req_t *req) {
  wifi_status_t status = wifi_get_status();
  const char *ip = status.ap_mode && status.ip[0] ? status.ip : "192.168.4.1";

  char location[48];
  snprintf(location, sizeof(location), "http://%s/", ip);

  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", location);
  httpd_resp_set_hdr(req, "Connection", "close");
  return httpd_resp_send(req, NULL, 0);
}

static esp_err_t captive_probe_handler(httpd_req_t *req) {
  return captive_redirect(req);
}

// True when the request's Host is one of the names the portal itself is served
// under, meaning the client already reached the device directly.
static bool host_is_local(httpd_req_t *req) {
  char host[80];
  if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK ||
      host[0] == '\0') {
    return false;
  }

  // Strip an optional :port suffix.
  char name[80];
  size_t len = strcspn(host, ":");
  if (len >= sizeof(name)) {
    len = sizeof(name) - 1;
  }
  memcpy(name, host, len);
  name[len] = '\0';

  wifi_status_t status = wifi_get_status();
  if (strcmp(name, status.ip) == 0) {
    return true;
  }

  const char *hostname = settings_get_string("hostname", APP_HOSTNAME_DEFAULT);
  if (strcasecmp(name, hostname) == 0) {
    return true;
  }

  char mdns[96];
  snprintf(mdns, sizeof(mdns), "%s.local", hostname);
  return strcasecmp(name, mdns) == 0;
}

static const char *get_content_type(const char *path) {
  const char *ext = strrchr(path, '.');
  if (!ext) {
    return "application/octet-stream";
  }
  if (strcmp(ext, ".html") == 0)
    return "text/html";
  if (strcmp(ext, ".css") == 0)
    return "text/css";
  if (strcmp(ext, ".js") == 0)
    return "application/javascript";
  if (strcmp(ext, ".json") == 0)
    return "application/json";
  if (strcmp(ext, ".webmanifest") == 0)
    return "application/manifest+json";
  if (strcmp(ext, ".svg") == 0)
    return "image/svg+xml";
  if (strcmp(ext, ".png") == 0)
    return "image/png";
  if (strcmp(ext, ".ico") == 0)
    return "image/x-icon";
  return "application/octet-stream";
}

// Minimal, self-contained recovery page served when the LittleFS web UI is
// missing (e.g. after a failed OTA). Plain HTML + a little inline CSS, and a
// standard <form> that uploads a combined OTA image to /api/ota. No external
// assets, so it works even when the filesystem is broken.
static esp_err_t send_recovery_page(httpd_req_t *req) {
  static const char page[] =
      "<!doctype html><html lang=en><meta charset=utf-8>"
      "<meta name=viewport content='width=device-width,initial-scale=1'>"
      "<title>OpenP1Bridge - herstel</title>"
      "<style>body{font-family:system-ui,sans-serif;max-width:32rem;"
      "margin:3rem auto;padding:0 1rem;color:#111;line-height:1.5}"
      "h1{font-size:1.25rem}code{background:#f2f2f2;padding:.1rem .3rem;"
      "border-radius:.25rem}form{margin-top:1.5rem;display:flex;"
      "flex-direction:column;gap:.75rem}input[type=file]{font-size:.9rem}"
      "button{padding:.6rem 1rem;border:0;border-radius:.5rem;"
      "background:#00bc7d;color:#fff;font-size:1rem;cursor:pointer}"
      "button:disabled{opacity:.6;cursor:default}"
      "#msg{font-size:.9rem;min-height:1.2em}</style>"
      "<h1>Pagina niet gevonden</h1>"
      "<p>De webinterface is niet beschikbaar. Dit gebeurt meestal na een "
      "mislukte update. Je kunt hieronder een nieuwe OTA-image uploaden om "
      "het apparaat te herstellen.</p>"
      "<form id=f method=post action=/api/ota enctype=multipart/form-data>"
      "<input id=file type=file name=file "
      "accept='.bin,application/octet-stream' required>"
      "<button id=btn type=submit>Uploaden en herstarten</button>"
      "</form><p id=msg></p>"
      "<script>"
      "var f=document.getElementById('f'),b=document.getElementById('btn'),"
      "m=document.getElementById('msg');"
      "f.onsubmit=function(e){e.preventDefault();"
      "var d=new FormData(f);b.disabled=true;m.textContent='Bezig met "
      "uploaden...';"
      "fetch('/api/ota',{method:'POST',body:d}).then(function(r){return "
      "r.json()})"
      ".then(function(j){m.textContent=j.message||'Klaar';"
      "if(j.status==='ok'){m.textContent='Update geinstalleerd, apparaat "
      "herstart...';}"
      "else{b.disabled=false}})"
      ".catch(function(){m.textContent='Upload mislukt';b.disabled=false})};"
      "</script></html>";

  httpd_resp_set_status(req, "404 Not Found");
  httpd_resp_set_type(req, "text/html");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t hello_get_handler(httpd_req_t *req) {
  const char *resp_str = (const char *)req->user_ctx;
  httpd_resp_send(req, resp_str, HTTPD_RESP_USE_STRLEN);
  return ESP_OK;
}

// Open a precompressed asset when available, falling back to the plain file.
static FILE *open_asset(const char *path, bool *gzipped) {
  char gz_path[200];
  snprintf(gz_path, sizeof(gz_path), "%s.gz", path);

  FILE *f = fopen(gz_path, "rb");
  if (f) {
    *gzipped = true;
    return f;
  }

  *gzipped = false;
  return fopen(path, "rb");
}

static esp_err_t static_file_get_handler(httpd_req_t *req) {
  // While in AP/captive-portal mode, a request for any host other than the
  // device itself is a client trying to reach the Internet: send it to the
  // UI.
  if (wifi_get_status().ap_mode && !host_is_local(req)) {
    return captive_redirect(req);
  }

  char rel_path[128];
  const char *uri = req->uri;
  const char *query = strchr(uri, '?');
  size_t uri_len = query ? (size_t)(query - uri) : strlen(uri);

  // Whether the *original* request looked like a page navigation (no file
  // extension) rather than an asset fetch. Used to decide between the recovery
  // page and a plain 404 when the UI is missing.
  bool is_page_navigation = true;
  for (size_t i = 0; i < uri_len; i++) {
    if (uri[i] == '.') {
      is_page_navigation = false;
      break;
    }
  }

  if (uri_len == 0 || (uri_len == 1 && uri[0] == '/')) {
    snprintf(rel_path, sizeof(rel_path), "/index.html");
  } else {
    if (uri_len >= sizeof(rel_path)) {
      httpd_resp_send_err(req, HTTPD_414_URI_TOO_LONG, "URI too long");
      return ESP_FAIL;
    }
    memcpy(rel_path, uri, uri_len);
    rel_path[uri_len] = '\0';
  }

  if (strstr(rel_path, "..") != NULL) {
    httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Forbidden");
    return ESP_FAIL;
  }

  char filepath[192];
  snprintf(filepath, sizeof(filepath), "%s%s", WWW_BASE_PATH, rel_path);

  bool gzipped = false;
  FILE *f = open_asset(filepath, &gzipped);
  if (!f && strchr(rel_path, '.') == NULL) {
    snprintf(filepath, sizeof(filepath), "%s%s.html", WWW_BASE_PATH, rel_path);
    f = open_asset(filepath, &gzipped);
  }
  if (!f) {
    snprintf(filepath, sizeof(filepath), "%s/200.html", WWW_BASE_PATH);
    f = open_asset(filepath, &gzipped);
  }
  if (!f) {
    ESP_LOGW(TAG, "File not found: %s (uri=%s, page_nav=%d)", filepath, uri,
             is_page_navigation ? 1 : 0);
    // A missing asset (the original request had a file extension) is a real
    // 404; only serve the recovery page for page navigations, i.e. when the
    // whole UI is gone.
    if (!is_page_navigation) {
      httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File not found");
      return ESP_FAIL;
    }
    // The web UI (LittleFS) is missing or broken — most likely after a failed
    // OTA. Serve a tiny, self-contained recovery page with a plain HTML OTA
    // upload form so the device can be reflashed without a serial connection.
    return send_recovery_page(req);
  }

  const char *content_type = get_content_type(filepath);
  httpd_resp_set_type(req, content_type);
  if (gzipped) {
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  }

  if (strncmp(filepath, WWW_BASE_PATH "/_app/immutable/",
              strlen(WWW_BASE_PATH "/_app/immutable/")) == 0) {
    httpd_resp_set_hdr(req, "Cache-Control",
                       "public, max-age=31536000, immutable");
  } else if (strcmp(content_type, "text/html") == 0 ||
             strstr(filepath, "service-worker.js") != NULL ||
             strstr(filepath, "manifest.webmanifest") != NULL) {
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
  } else {
    httpd_resp_set_hdr(req, "Cache-Control", "public, max-age=86400");
  }

  char buf[HTTP_CHUNK_SIZE];
  size_t read_bytes;
  while ((read_bytes = fread(buf, 1, sizeof(buf), f)) > 0) {
    if (httpd_resp_send_chunk(req, buf, read_bytes) != ESP_OK) {
      fclose(f);
      httpd_resp_sendstr_chunk(req, NULL);
      return ESP_FAIL;
    }
  }

  fclose(f);
  httpd_resp_send_chunk(req, NULL, 0);
  return ESP_OK;
}

static const httpd_uri_t hello_uri = {
    .uri = "/hello",
    .method = HTTP_GET,
    .handler = hello_get_handler,
    .user_ctx = "Hello World!",
};

// OS connectivity-probe endpoints. Intercepting these (before the static
// catch-all) is what makes the OS notice the captive portal and open the
// page.
static const httpd_uri_t captive_probe_uris[] = {
    {.uri = "/generate_204",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
    {.uri = "/gen_204", .method = HTTP_GET, .handler = captive_probe_handler},
    {.uri = "/hotspot-detect.html",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
    {.uri = "/library/test/success.html",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
    {.uri = "/connecttest.txt",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
    {.uri = "/redirect", .method = HTTP_GET, .handler = captive_probe_handler},
    {.uri = "/ncsi.txt", .method = HTTP_GET, .handler = captive_probe_handler},
    {.uri = "/canonical.html",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
    {.uri = "/success.txt",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
    {.uri = "/kindle-wifi/wifistub.html",
     .method = HTTP_GET,
     .handler = captive_probe_handler},
};

static const httpd_uri_t static_uri = {
    .uri = "/*",
    .method = HTTP_GET,
    .handler = static_file_get_handler,
};

httpd_handle_t http_server_handle(void) { return s_server; }

esp_err_t http_server_start(void) {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.lru_purge_enable = true;
  config.uri_match_fn = httpd_uri_match_wildcard;
  // hello + websocket + OTA + 10 captive-probe URIs + the static catch-all
  // exceed the default of 8 handlers; if the catch-all fails to register
  // every request 404s.
  config.max_uri_handlers = 20;
  // Serving the precompressed webapp (many chunks + LittleFS) needs more
  // stack than the 4 KB default; too little shows up as a FreeRTOS mutex
  // assert.
  config.stack_size = 8192;
  // Large OTA uploads can have gaps between chunks; allow a generous receive
  // timeout so a slow Wi-Fi link does not abort the update.
  config.recv_wait_timeout = 30;
  config.send_wait_timeout = 30;

  ESP_LOGI(TAG, "Starting HTTP server on port %d", config.server_port);
  esp_err_t ret = httpd_start(&s_server, &config);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Failed to start HTTP server: %s", esp_err_to_name(ret));
    s_server = NULL;
    return ret;
  }

  httpd_register_uri_handler(s_server, &hello_uri);
  // Register the WebSocket endpoint before the catch-all static handler.
  websocket_register(s_server);
  // OTA upload endpoint (POST /api/ota) must also win over the catch-all.
  ota_register(s_server);
  // Captive-portal probes must also win over the catch-all.
  for (size_t i = 0;
       i < sizeof(captive_probe_uris) / sizeof(captive_probe_uris[0]); i++) {
    httpd_register_uri_handler(s_server, &captive_probe_uris[i]);
  }
  esp_err_t static_ret = httpd_register_uri_handler(s_server, &static_uri);
  if (static_ret != ESP_OK) {
    ESP_LOGE(TAG, "Failed to register static handler: %s",
             esp_err_to_name(static_ret));
  }
  return ESP_OK;
}
