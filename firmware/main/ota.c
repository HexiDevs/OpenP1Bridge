#include "ota.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"

#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "led.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = APP_LOG_TAG;

#define OTA_MAGIC "OP1B"
#define OTA_HEADER_LEN 16
#define OTA_CHUNK 4096
#define OTA_BOUNDARY_MAX 80

static volatile bool s_in_progress = false;
static bool s_fs_unmounted = false;

bool ota_in_progress(void) { return s_in_progress; }

// Re-mount LittleFS after a failed update so the running firmware keeps serving
// the web UI. Best-effort: a corrupt image simply fails to mount and is logged.
static void remount_fs(void) {
  if (!s_fs_unmounted) {
    return;
  }
  esp_vfs_littlefs_conf_t conf = {
      .base_path = WWW_BASE_PATH,
      .partition_label = "storage",
      .format_if_mount_failed = false,
      .dont_mount = false,
  };
  if (esp_vfs_littlefs_register(&conf) == ESP_OK) {
    ESP_LOGI(TAG, "LittleFS remounted after aborted update");
  } else {
    ESP_LOGE(TAG, "LittleFS remount failed; web UI unavailable until reboot");
  }
  s_fs_unmounted = false;
}

// Little-endian readers for the fixed header.
static uint16_t rd_u16(const uint8_t *p) {
  return (uint16_t)(p[0] | (p[1] << 8));
}
static uint32_t rd_u32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

// ---------------------------------------------------------------------------
// Request body abstraction
//
// The OTA image can arrive either as a raw body (the SvelteKit app posts the
// file directly with application/octet-stream) or as a multipart/form-data
// upload (the plain-HTML recovery page uses a normal <form>). This reader hides
// the difference: it yields only the file bytes in both cases.
// ---------------------------------------------------------------------------

typedef struct {
  httpd_req_t *req;
  bool multipart;
  char boundary[OTA_BOUNDARY_MAX]; // e.g. "----WebKitFormBoundary..."
  size_t boundary_len;
  size_t boundary_scan; // how many trailing bytes may match boundary
  bool done;            // reached the closing boundary
  // Small pushback buffer so multipart parsing can "unread" bytes.
  uint8_t stash[OTA_CHUNK];
  size_t stash_len;
  size_t stash_pos;
} body_reader_t;

// Extract the boundary from a Content-Type header value like
// "multipart/form-data; boundary=----WebKitFormBoundaryXYZ".
static bool parse_boundary(const char *content_type, char *out,
                           size_t out_len) {
  const char *b = strstr(content_type, "boundary=");
  if (!b) {
    return false;
  }
  b += strlen("boundary=");
  if (*b == '"') {
    b++;
  }
  size_t i = 0;
  while (b[i] && b[i] != '"' && b[i] != ';' && b[i] != '\r' && b[i] != '\n' &&
         i + 1 < out_len) {
    out[i] = b[i];
    i++;
  }
  out[i] = '\0';
  return i > 0;
}

// Read one chunk of raw request bytes into `buf`. Returns >0 bytes, 0 on end.
static int raw_read(body_reader_t *r, uint8_t *buf, size_t len) {
  if (r->stash_pos < r->stash_len) {
    size_t n = r->stash_len - r->stash_pos;
    if (n > len) {
      n = len;
    }
    memcpy(buf, r->stash + r->stash_pos, n);
    r->stash_pos += n;
    return (int)n;
  }
  return httpd_req_recv(r->req, (char *)buf, len);
}

// Initialise the reader from the request headers.
static void reader_init(body_reader_t *r, httpd_req_t *req) {
  memset(r, 0, sizeof(*r));
  r->req = req;

  char ct[128];
  if (httpd_req_get_hdr_value_str(req, "Content-Type", ct, sizeof(ct)) ==
          ESP_OK &&
      strstr(ct, "multipart/form-data") != NULL) {
    r->multipart = parse_boundary(ct, r->boundary, sizeof(r->boundary));
    r->boundary_len = strlen(r->boundary);
    if (r->multipart) {
      ESP_LOGI(TAG, "OTA: multipart upload, boundary '%s'", r->boundary);
    }
  }
}

// For multipart, skip everything up to and including the blank line that ends
// the part headers, i.e. the start of the file data. Returns false on error.
static bool multipart_skip_headers(body_reader_t *r) {
  // Read into the stash until we find "\r\n\r\n".
  size_t filled = 0;
  while (filled < sizeof(r->stash) - 1) {
    int n = httpd_req_recv(r->req, (char *)r->stash + filled,
                           sizeof(r->stash) - 1 - filled);
    if (n <= 0) {
      return false;
    }
    filled += (size_t)n;
    r->stash[filled] = '\0';
    char *sep = strstr((char *)r->stash, "\r\n\r\n");
    if (sep) {
      size_t data_off = (size_t)(sep - (char *)r->stash) + 4;
      // Drop the header portion; keep the remaining data in the stash.
      memmove(r->stash, r->stash + data_off, filled - data_off);
      r->stash_len = filled - data_off;
      r->stash_pos = 0;
      return true;
    }
  }
  return false;
}

// Find `needle` in the binary buffer `hay` (length `hay_len`). Unlike strstr,
// this is safe for data containing NUL bytes. Returns the offset or -1.
static long mem_find(const uint8_t *hay, size_t hay_len, const uint8_t *needle,
                     size_t needle_len) {
  if (needle_len == 0 || hay_len < needle_len) {
    return -1;
  }
  for (size_t i = 0; i + needle_len <= hay_len; i++) {
    if (hay[i] == needle[0] && memcmp(hay + i, needle, needle_len) == 0) {
      return (long)i;
    }
  }
  return -1;
}

// Read file bytes, stripping the multipart trailer if present.
static int reader_read(body_reader_t *r, uint8_t *buf, size_t len) {
  if (!r->multipart) {
    return raw_read(r, buf, len);
  }
  if (r->done) {
    return 0;
  }

  // The closing boundary is "\r\n--<boundary>". Keep a tail of
  // (boundary_len + 4) bytes unread so a boundary split across chunks is still
  // detected; only emit bytes that cannot be part of the trailer.
  char needle[OTA_BOUNDARY_MAX + 8];
  snprintf(needle, sizeof(needle), "\r\n--%s", r->boundary);
  size_t needle_len = strlen(needle);
  size_t guard = needle_len;

  while (1) {
    size_t avail = r->stash_len - r->stash_pos;

    // Look for the closing boundary in the available (binary) data.
    long hit = -1;
    if (avail >= needle_len) {
      hit = mem_find(r->stash + r->stash_pos, avail, (const uint8_t *)needle,
                     needle_len);
    }

    if (hit >= 0) {
      // Emit everything before the boundary, then stop.
      size_t emit = (size_t)hit;
      if (emit > len) {
        emit = len;
      }
      memcpy(buf, r->stash + r->stash_pos, emit);
      r->stash_pos += emit;
      if (r->stash_pos >= r->stash_len || (size_t)hit <= len) {
        r->done = true;
      }
      return (int)emit;
    }

    // No boundary yet. We can safely emit everything except the last
    // `guard` bytes (which might be the start of a boundary split across
    // reads).
    if (avail > guard) {
      size_t emit = avail - guard;
      if (emit > len) {
        emit = len;
      }
      memcpy(buf, r->stash + r->stash_pos, emit);
      r->stash_pos += emit;
      return (int)emit;
    }

    // Not enough data to emit safely: compact the stash and read more.
    if (r->stash_pos > 0) {
      memmove(r->stash, r->stash + r->stash_pos, avail);
      r->stash_len = avail;
      r->stash_pos = 0;
    }
    if (r->stash_len >= sizeof(r->stash)) {
      // Stash is full but holds only guard bytes: emit them to make progress.
      size_t emit = r->stash_len;
      if (emit > len) {
        emit = len;
      }
      memcpy(buf, r->stash, emit);
      r->stash_pos = emit;
      return (int)emit;
    }
    int n = httpd_req_recv(r->req, (char *)r->stash + r->stash_len,
                           sizeof(r->stash) - r->stash_len);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) {
      // A slow link: keep waiting for more data rather than aborting.
      continue;
    }
    if (n <= 0) {
      // End of stream: emit whatever is left, then stop.
      size_t emit = r->stash_len - r->stash_pos;
      if (emit > len) {
        emit = len;
      }
      memcpy(buf, r->stash + r->stash_pos, emit);
      r->stash_pos += emit;
      r->done = true;
      return (int)emit;
    }
    r->stash_len += (size_t)n;
  }
}

// Read exactly `len` bytes of file data. Returns bytes read (< len on error).
static int reader_read_exact(body_reader_t *r, uint8_t *buf, size_t len) {
  size_t got = 0;
  while (got < len) {
    int n = reader_read(r, buf + got, len - got);
    if (n <= 0) {
      break;
    }
    got += (size_t)n;
  }
  return (int)got;
}

static void send_json(httpd_req_t *req, const char *status, const char *msg) {
  char body[192];
  snprintf(body, sizeof(body), "{\"status\":\"%s\",\"message\":\"%s\"}", status,
           msg);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t ota_post_handler(httpd_req_t *req) {
  if (s_in_progress) {
    httpd_resp_set_status(req, "409 Conflict");
    send_json(req, "error", "update already in progress");
    return ESP_OK;
  }
  s_in_progress = true;
  // Fast cyan blink while the update is being received/written.
  led_status_set_color("ota", LED_PRIO_OTA, 0, 255, 255, LED_PATTERN_BLINK,
                       250);

  esp_err_t result = ESP_FAIL;
  const char *err_msg = "update failed";
  esp_ota_handle_t ota = 0;
  const esp_partition_t *app_part = NULL;
  bool ota_started = false;
  body_reader_t *reader = calloc(1, sizeof(body_reader_t));
  if (!reader) {
    s_in_progress = false;
    led_status_clear("ota");
    httpd_resp_set_status(req, "500 Internal Server Error");
    send_json(req, "error", "out of memory");
    return ESP_OK;
  }
  reader_init(reader, req);

  // For multipart uploads, skip the part headers to reach the file data.
  if (reader->multipart && !multipart_skip_headers(reader)) {
    err_msg = "malformed multipart upload";
    goto done;
  }

  uint8_t hdr[OTA_HEADER_LEN];
  if (reader_read_exact(reader, hdr, sizeof(hdr)) != (int)sizeof(hdr)) {
    err_msg = "short header";
    goto done;
  }
  if (memcmp(hdr, OTA_MAGIC, 4) != 0) {
    err_msg = "bad magic (not an OpenP1Bridge OTA image)";
    goto done;
  }
  uint16_t version = rd_u16(hdr + 4);
  if (version != 1) {
    err_msg = "unsupported OTA format version";
    goto done;
  }
  uint32_t app_len = rd_u32(hdr + 8);
  uint32_t fs_len = rd_u32(hdr + 12);
  if (app_len == 0) {
    err_msg = "empty app image";
    goto done;
  }

  app_part = esp_ota_get_next_update_partition(NULL);
  if (!app_part) {
    err_msg = "no OTA partition available";
    goto done;
  }
  if (app_len > app_part->size) {
    err_msg = "app image too large for OTA slot";
    goto done;
  }

  ESP_LOGI(TAG, "OTA: app %u bytes, fs %u bytes -> %s", (unsigned)app_len,
           (unsigned)fs_len, app_part->label);

  esp_err_t err = esp_ota_begin(app_part, app_len, &ota);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
    err_msg = "esp_ota_begin failed";
    goto done;
  }
  ota_started = true;

  // Stream the app image into the OTA slot.
  uint8_t *buf = malloc(OTA_CHUNK);
  if (!buf) {
    err_msg = "out of memory";
    goto done;
  }
  uint32_t remaining = app_len;
  while (remaining > 0) {
    size_t want = remaining < OTA_CHUNK ? remaining : OTA_CHUNK;
    int r = reader_read(reader, buf, want);
    if (r <= 0) {
      free(buf);
      err_msg = "upload interrupted (app)";
      goto done;
    }
    err = esp_ota_write(ota, buf, (size_t)r);
    if (err != ESP_OK) {
      free(buf);
      ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
      err_msg = "flash write failed (app)";
      goto done;
    }
    remaining -= (uint32_t)r;
  }
  free(buf);

  err = esp_ota_end(ota);
  ota_started = false;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
    err_msg = "app image validation failed";
    goto done;
  }

  // Write the LittleFS image to the `storage` partition. It must be unmounted
  // first; on any failure the device keeps running the current firmware.
  if (fs_len > 0) {
    const esp_partition_t *fs_part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    if (!fs_part) {
      err_msg = "storage partition not found";
      goto done;
    }
    if (fs_len > fs_part->size) {
      err_msg = "filesystem image too large for storage partition";
      goto done;
    }

    esp_vfs_littlefs_unregister("storage");
    s_fs_unmounted = true;

    err = esp_partition_erase_range(fs_part, 0, fs_part->size);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "erase storage failed: %s", esp_err_to_name(err));
      err_msg = "erase storage failed";
      goto done;
    }

    uint8_t *fbuf = malloc(OTA_CHUNK);
    if (!fbuf) {
      err_msg = "out of memory";
      goto done;
    }
    uint32_t fs_remaining = fs_len;
    uint32_t offset = 0;
    while (fs_remaining > 0) {
      size_t want = fs_remaining < OTA_CHUNK ? fs_remaining : OTA_CHUNK;
      int r = reader_read(reader, fbuf, want);
      if (r <= 0) {
        free(fbuf);
        err_msg = "upload interrupted (filesystem)";
        goto done;
      }
      err = esp_partition_write(fs_part, offset, fbuf, (size_t)r);
      if (err != ESP_OK) {
        free(fbuf);
        ESP_LOGE(TAG, "storage write failed: %s", esp_err_to_name(err));
        err_msg = "flash write failed (filesystem)";
        goto done;
      }
      offset += (uint32_t)r;
      fs_remaining -= (uint32_t)r;
    }
    free(fbuf);
    ESP_LOGI(TAG, "OTA: filesystem image written (%u bytes)", (unsigned)fs_len);
  }

  // Everything is written and validated: switch the boot partition.
  err = esp_ota_set_boot_partition(app_part);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "set_boot_partition failed: %s", esp_err_to_name(err));
    err_msg = "failed to switch boot partition";
    goto done;
  }

  result = ESP_OK;

done:
  free(reader);
  if (ota_started) {
    esp_ota_abort(ota);
  }
  s_in_progress = false;
  led_status_clear("ota");

  if (result == ESP_OK) {
    led_status_set_color("restart", LED_PRIO_CRITICAL, 255, 255, 255,
                         LED_PATTERN_SOLID, 0);
    ESP_LOGI(TAG, "OTA complete, restarting");
    send_json(req, "ok", "update complete, restarting");
    // Give the response time to flush before rebooting.
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
  } else {
    ESP_LOGE(TAG, "OTA failed: %s", err_msg);
    // The filesystem may have been unmounted (and possibly erased) before the
    // failure; remount so the current firmware keeps serving the web UI.
    remount_fs();
    httpd_resp_set_status(req, "500 Internal Server Error");
    send_json(req, "error", err_msg);
  }
  return ESP_OK;
}

static const httpd_uri_t ota_uri = {
    .uri = "/api/ota",
    .method = HTTP_POST,
    .handler = ota_post_handler,
};

esp_err_t ota_register(httpd_handle_t server) {
  return httpd_register_uri_handler(server, &ota_uri);
}
