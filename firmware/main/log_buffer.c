#include "log_buffer.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "websocket.h"

// Ring buffer of recent log lines. Each line is stored NUL-terminated; the
// buffer holds LOG_LINE_MAX bytes per slot and LOG_LINES slots. When full, the
// oldest line is overwritten.
#define LOG_LINES 128
#define LOG_LINE_MAX 192

static char s_lines[LOG_LINES][LOG_LINE_MAX];
static int s_count; // number of valid lines (<= LOG_LINES)
static int s_head;  // index of the oldest line
// Monotonically increasing counter of every line ever pushed; used to know
// which lines are new when broadcasting.
static unsigned s_seq;

static vprintf_like_t s_original_vprintf;

// When false, the push task does not broadcast log lines. Toggled globally by
// the web UI's "Live" switch via the `set_logs_live` command.
static volatile bool s_live_enabled;

// Append one already-formatted line (without trailing newline) to the ring.
static void push_line(const char *line) {
  int idx;
  if (s_count < LOG_LINES) {
    idx = (s_head + s_count) % LOG_LINES;
    s_count++;
  } else {
    idx = s_head;
    s_head = (s_head + 1) % LOG_LINES;
  }
  strncpy(s_lines[idx], line, LOG_LINE_MAX - 1);
  s_lines[idx][LOG_LINE_MAX - 1] = '\0';
  s_seq++;
}

// vprintf hook: format into a local buffer, store the line(s), then forward to
// the original UART vprintf.
static int log_vprintf(const char *fmt, va_list args) {
  char buf[LOG_LINE_MAX];
  va_list copy;
  va_copy(copy, args);
  int n = vsnprintf(buf, sizeof(buf), fmt, copy);
  va_end(copy);

  if (n > 0) {
    // ESP-IDF passes a trailing "\n"; store the line without it, and split on
    // any embedded newlines so each entry is a single line.
    char *start = buf;
    for (char *p = buf; *p; p++) {
      if (*p == '\n' || *p == '\r') {
        *p = '\0';
        if (start[0]) {
          push_line(start);
        }
        start = p + 1;
      }
    }
    if (start[0]) {
      push_line(start);
    }
  }

  return s_original_vprintf ? s_original_vprintf(fmt, args) : n;
}

void log_buffer_init(void) {
  s_original_vprintf = esp_log_set_vprintf(log_vprintf);
}

cJSON *log_buffer_json(void) {
  cJSON *arr = cJSON_CreateArray();
  for (int i = 0; i < s_count; i++) {
    const char *line = s_lines[(s_head + i) % LOG_LINES];
    cJSON_AddItemToArray(arr, cJSON_CreateString(line));
  }
  return arr;
}

// Broadcast new log lines to connected clients as `log` notifications. Runs on
// its own task so the vprintf hook never touches the WebSocket layer directly.
static void log_push_task(void *arg) {
  (void)arg;
  unsigned last_seq = s_seq;
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(500));

    unsigned now = s_seq;
    // While live streaming is off, keep the cursor current so enabling it does
    // not dump the whole backlog.
    if (!s_live_enabled) {
      last_seq = now;
      continue;
    }
    if (now == last_seq) {
      continue;
    }

    // Collect the lines added since the last broadcast (bounded by the ring).
    unsigned new_count = now - last_seq;
    if (new_count > (unsigned)s_count) {
      new_count = (unsigned)s_count;
    }

    cJSON *arr = cJSON_CreateArray();
    for (unsigned i = 0; i < new_count; i++) {
      // The newest line is at (s_head + s_count - 1); walk backwards.
      int idx = (s_head + s_count - (int)new_count + (int)i) % LOG_LINES;
      if (idx < 0) {
        idx += LOG_LINES;
      }
      cJSON_AddItemToArray(arr, cJSON_CreateString(s_lines[idx]));
    }
    websocket_broadcast_event("log", arr);
    last_seq = now;
  }
}

void log_push_start(void) {
  xTaskCreate(log_push_task, "log_push", 4096, NULL, 3, NULL);
}

void log_set_live(bool enabled) { s_live_enabled = enabled; }
