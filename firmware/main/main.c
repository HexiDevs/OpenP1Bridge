#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "mdns.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef WIFI_SSID
#define WIFI_SSID CONFIG_WIFI_SSID
#endif

#ifndef WIFI_PASS
#define WIFI_PASS CONFIG_WIFI_PASSWORD
#endif

#define WWW_BASE_PATH "/www"
#define HTTP_CHUNK_SIZE 1024

#define LED_GPIO CONFIG_LED_GPIO
#define LED_COUNT 1
#define LED_BRIGHTNESS 30 // 0-255
#define RAINBOW_STEP_MS 20
#define LOG_INTERVAL_MS 5000

static const char *TAG = "OpenP1Bridge";

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    wifi_event_sta_disconnected_t *event =
        (wifi_event_sta_disconnected_t *)event_data;
    ESP_LOGW(TAG, "Wi-Fi disconnected (reason=%d), retrying...", event->reason);
    esp_wifi_connect();
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    ESP_LOGI(TAG, "Wi-Fi connected, IP: " IPSTR, IP2STR(&event->ip_info.ip));
  }
}

static void wifi_init_sta(void) {
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
      ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    ret = nvs_flash_init();
  }

  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(ret));
    return;
  }

  esp_netif_init();
  esp_event_loop_create_default();
  esp_netif_t *sta_netif = esp_netif_create_default_wifi_sta();
  esp_netif_set_hostname(sta_netif, "openp1bridge");

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_wifi_init(&cfg);

  esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                      &wifi_event_handler, NULL, NULL);
  esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                      &wifi_event_handler, NULL, NULL);

  wifi_config_t wifi_config = {0};
  snprintf((char *)wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid), "%s",
           WIFI_SSID);
  snprintf((char *)wifi_config.sta.password, sizeof(wifi_config.sta.password),
           "%s", WIFI_PASS);
  wifi_config.sta.threshold.authmode =
      (strlen(WIFI_PASS) > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

  esp_wifi_set_mode(WIFI_MODE_STA);
  esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
  esp_wifi_start();

  ESP_LOGI(TAG, "Connecting to Wi-Fi SSID: %s", WIFI_SSID);
  esp_wifi_connect();
}

static void mdns_start(void) {
  mdns_init();
  mdns_hostname_set("openp1bridge");
  mdns_instance_name_set("OpenP1Bridge");

  mdns_txt_item_t http_txt[] = {
      {"path", "/"},
  };
  mdns_service_add("OpenP1Bridge Web", "_http", "_tcp", 80, http_txt,
                   sizeof(http_txt) / sizeof(http_txt[0]));

  ESP_LOGI(TAG, "mDNS started: http://openp1bridge.local");
}

static void littlefs_init(void) {
  esp_vfs_littlefs_conf_t conf = {
      .base_path = WWW_BASE_PATH,
      .partition_label = "storage",
      .format_if_mount_failed = false,
      .dont_mount = false,
  };

  esp_err_t ret = esp_vfs_littlefs_register(&conf);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Failed to mount LittleFS (%s)", esp_err_to_name(ret));
    return;
  }

  size_t total = 0, used = 0;
  if (esp_littlefs_info("storage", &total, &used) == ESP_OK) {
    ESP_LOGI(TAG, "LittleFS mounted: %u/%u bytes used", (unsigned)used,
             (unsigned)total);
  }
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
  char rel_path[128];
  const char *uri = req->uri;
  const char *query = strchr(uri, '?');
  size_t uri_len = query ? (size_t)(query - uri) : strlen(uri);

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
    ESP_LOGW(TAG, "File not found: %s", filepath);
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File not found");
    return ESP_FAIL;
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

static const httpd_uri_t static_uri = {
    .uri = "/*",
    .method = HTTP_GET,
    .handler = static_file_get_handler,
};

static httpd_handle_t start_webserver(void) {
  httpd_handle_t server = NULL;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.lru_purge_enable = true;
  config.uri_match_fn = httpd_uri_match_wildcard;
  // Serving the precompressed webapp (many chunks + LittleFS) needs more stack
  // than the 4 KB default; too little shows up as a FreeRTOS mutex assert.
  config.stack_size = 8192;

  ESP_LOGI(TAG, "Starting HTTP server on port %d", config.server_port);
  if (httpd_start(&server, &config) == ESP_OK) {
    httpd_register_uri_handler(server, &hello_uri);
    httpd_register_uri_handler(server, &static_uri);
    return server;
  }

  ESP_LOGE(TAG, "Failed to start HTTP server");
  return NULL;
}

static led_strip_handle_t configure_led(void) {
  led_strip_config_t strip_config = {
      .strip_gpio_num = LED_GPIO,
      .max_leds = LED_COUNT,
      .led_model = LED_MODEL_WS2812,
      .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
  };

  led_strip_rmt_config_t rmt_config = {
      .resolution_hz = 10 * 1000 * 1000, // 10 MHz
  };

  led_strip_handle_t led_strip = NULL;
  if (led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip) ==
      ESP_OK) {
    led_strip_clear(led_strip);
  } else {
    ESP_LOGE(TAG, "Failed to initialize LED strip");
  }
  return led_strip;
}

void app_main(void) {
  ESP_LOGI(TAG, "OpenP1Bridge firmware started");

  littlefs_init();
  wifi_init_sta();
  mdns_start();
  start_webserver();

  led_strip_handle_t led_strip = configure_led();
  uint16_t hue = 0;
  TickType_t last_log = xTaskGetTickCount();

  while (1) {
    if (led_strip) {
      led_strip_set_pixel_hsv(led_strip, 0, hue, 255, LED_BRIGHTNESS);
      led_strip_refresh(led_strip);
    }

    TickType_t now = xTaskGetTickCount();
    if ((now - last_log) >= pdMS_TO_TICKS(LOG_INTERVAL_MS)) {
      ESP_LOGI(TAG, "LED HSV: (%u, 255, %u)", hue, LED_BRIGHTNESS);
      last_log = now;
    }

    hue = (hue + 1) % 360;
    vTaskDelay(pdMS_TO_TICKS(RAINBOW_STEP_MS));
  }
}
