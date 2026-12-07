#include "p1_source.h"

#include "app_config.h"
#include "p1_dsmr.h"
#include "p1_source_local.h"
#include "settings.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Local P1 source: DSMR over UART.
//
// The production board feeds the P1 signal into RX GPIO 12. The signal is
// already level-shifted/converted to a normal UART TX line, so no inversion is
// applied. DSMR v5 runs at 115200 8N1; the baud rate is configurable for older
// meters. The telegram parsing itself lives in p1_dsmr.c.

#define P1_UART_PORT ((uart_port_t)P1_LOCAL_UART_PORT)
#define P1_RX_GPIO P1_LOCAL_RX_GPIO
// A full 3-phase DSMR5 telegram (per-phase voltage/current, sag/swell counters,
// gas) can exceed 2 KB, so size the driver buffer and telegram buffer to hold
// the whole thing without truncating the trailing L2/L3 lines.
#define P1_RX_BUF_SIZE 4096
#define P1_TELEGRAM_MAX 4096
#define P1_DEFAULT_BAUD P1_LOCAL_DEFAULT_BAUD

static const char *TAG = APP_LOG_TAG;

static p1_sink_fn s_sink;
static TaskHandle_t s_task;
static p1_reading_t s_acc; // accumulated across telegrams

static void local_task(void *arg) {
  (void)arg;
  uint8_t buf[256];
  char telegram[P1_TELEGRAM_MAX];
  size_t len = 0;
  bool in_telegram = false;
  bool saw_bang = false; // seen '!' (start of the CRC trailer)
  int crc_hex = 0;       // hex digits collected after '!'

  while (1) {
    int n = uart_read_bytes(P1_UART_PORT, buf, sizeof(buf), pdMS_TO_TICKS(500));
    for (int i = 0; i < n; i++) {
      char c = (char)buf[i];
      if (!in_telegram) {
        if (c == '/') {
          in_telegram = true;
          saw_bang = false;
          crc_hex = 0;
          len = 0;
          telegram[len++] = c;
        }
        continue;
      }

      if (len < sizeof(telegram) - 1) {
        telegram[len++] = c;
      }

      // A DSMR telegram ends with '!' + 4 hex CRC digits + CRLF. Only treat a
      // newline as the terminator once that trailer has been seen; the body
      // itself contains many newlines (one per OBIS line).
      if (c == '!') {
        saw_bang = true;
        crc_hex = 0;
      } else if (saw_bang && crc_hex < 4) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
            (c >= 'a' && c <= 'f')) {
          crc_hex++;
        } else {
          // Not a CRC digit: the '!' was part of the body, keep scanning.
          saw_bang = false;
        }
      }

      if (c == '\n' && saw_bang && crc_hex == 4) {
        telegram[len] = '\0';
        if (p1_dsmr_parse(telegram, &s_acc)) {
          s_acc.valid = true;
          ESP_LOGI(TAG, "DSMR telegram %u bytes: L1 %.0fV L2 %.0fV L3 %.0fV",
                   (unsigned)len, s_acc.voltage_v, s_acc.voltage_l2_v,
                   s_acc.voltage_l3_v);
          if (s_sink) {
            s_sink(&s_acc);
          }
        } else {
          ESP_LOGW(TAG, "Invalid DSMR telegram (CRC), %u bytes", (unsigned)len);
        }
        in_telegram = false;
        saw_bang = false;
        crc_hex = 0;
        len = 0;
      }
    }
  }
}

static bool local_start(const cJSON *cfg, p1_sink_fn sink) {
  (void)cfg;
  s_sink = sink;

  int baud = settings_get_int("baudRate", P1_DEFAULT_BAUD);
  if (baud <= 0) {
    baud = P1_DEFAULT_BAUD;
  }

  uart_config_t config = {
      .baud_rate = baud,
      .data_bits = UART_DATA_8_BITS,
      .parity = UART_PARITY_DISABLE,
      .stop_bits = UART_STOP_BITS_1,
      .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
      .source_clk = UART_SCLK_DEFAULT,
  };

  esp_err_t err =
      uart_driver_install(P1_UART_PORT, P1_RX_BUF_SIZE, 0, 0, NULL, 0);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "uart_driver_install failed: %s", esp_err_to_name(err));
    return false;
  }
  uart_param_config(P1_UART_PORT, &config);
  // RX only; the signal is already a normal (non-inverted) UART TX line.
  uart_set_pin(P1_UART_PORT, -1, P1_RX_GPIO, -1, -1);

  // The task keeps a P1_TELEGRAM_MAX-byte telegram buffer on its stack, so the
  // stack must be comfortably larger than that (plus parser/printf overhead).
  xTaskCreate(local_task, "p1_local", 8192, NULL, 5, &s_task);
  ESP_LOGI(TAG, "Local DSMR UART on RX GPIO %d @ %d baud", P1_RX_GPIO, baud);
  return true;
}

static void local_stop(void) {
  if (s_task) {
    vTaskDelete(s_task);
    s_task = NULL;
  }
  uart_driver_delete(P1_UART_PORT);
}

static const p1_source_t k_local = {
    .id = "local",
    .label = "Lokale P1 (DSMR UART)",
    .start = local_start,
    .stop = local_stop,
};

const p1_source_t *p1_source_local(void) { return &k_local; }
