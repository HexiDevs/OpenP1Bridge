#include "modbus_slave.h"

#include <string.h>

#include "app_config.h"
#include "modbus_crc.h"
#include "rs485.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// A Modbus RTU request is at most 256 bytes; a read response is at most 5 +
// 125*2 = 255 bytes plus the CRC. The request/response gap (3.5 character
// times) is approximated with a short read timeout so a frame is processed once
// the line falls silent.
#define MODBUS_MAX_READ 125
#define MODBUS_MAX_ADU 256
#define MODBUS_FRAME_GAP_MS 6

static const char *TAG = APP_LOG_TAG;

static TaskHandle_t s_task;
static uint8_t s_slave_id;
static bool s_auto_address;
static modbus_read_fn s_read;
static volatile int64_t s_last_request_ms;

static void append_crc(uint8_t *buf, size_t len) {
  uint16_t crc = modbus_crc16(buf, len);
  buf[len] = (uint8_t)(crc & 0xFF);
  buf[len + 1] = (uint8_t)(crc >> 8);
}

static void send_exception(uint8_t addr, uint8_t func, uint8_t code) {
  uint8_t resp[5];
  resp[0] = addr;
  resp[1] = (uint8_t)(func | 0x80);
  resp[2] = code;
  append_crc(resp, 3);
  rs485_send(resp, sizeof(resp));
  rs485_flush_rx();
}

static void handle_frame(const uint8_t *frame, size_t len) {
  if (len < 4 || len > MODBUS_MAX_ADU) {
    return;
  }

  uint16_t crc = modbus_crc16(frame, len - 2);
  uint16_t rx_crc = (uint16_t)(frame[len - 2] | (frame[len - 1] << 8));
  if (crc != rx_crc) {
    return;
  }

  uint8_t addr = frame[0];
  uint8_t func = frame[1];
  if (s_auto_address && s_slave_id == 0 && addr != 0 &&
      (func == 0x03 || func == 0x04)) {
    s_slave_id = addr;
    ESP_LOGI(TAG, "Auto Modbus address %u", addr);
  }
  if (addr != s_slave_id && addr != 0) {
    return; // Not addressed to us.
  }
  bool reply = addr != 0; // Broadcast requests are not answered.

  s_last_request_ms = esp_timer_get_time() / 1000;

  if (func == 0x03 || func == 0x04) {
    if (len != 8) {
      return;
    }
    uint16_t start = (uint16_t)((frame[2] << 8) | frame[3]);
    uint16_t qty = (uint16_t)((frame[4] << 8) | frame[5]);
    if (qty < 1 || qty > MODBUS_MAX_READ) {
      if (reply) {
        send_exception(addr, func, 0x03);
      }
      return;
    }

    uint16_t regs[MODBUS_MAX_READ];
    if (!s_read || !s_read(start, qty, regs)) {
      if (reply) {
        send_exception(addr, func, 0x02);
      }
      return;
    }
    if (!reply) {
      return;
    }

    uint8_t resp[MODBUS_MAX_ADU];
    resp[0] = addr;
    resp[1] = func;
    resp[2] = (uint8_t)(qty * 2);
    for (uint16_t i = 0; i < qty; i++) {
      resp[3 + i * 2] = (uint8_t)(regs[i] >> 8);
      resp[4 + i * 2] = (uint8_t)(regs[i] & 0xFF);
    }
    size_t rlen = 3 + (size_t)qty * 2;
    append_crc(resp, rlen);
    rs485_send(resp, rlen + 2);
    rs485_flush_rx();
  } else if (func == 0x06) {
    // Write single register: accept and ignore, echoing the request.
    if (!reply || len != 8) {
      return;
    }
    uint8_t resp[8];
    memcpy(resp, frame, 6);
    append_crc(resp, 6);
    rs485_send(resp, sizeof(resp));
    rs485_flush_rx();
  } else if (func == 0x10) {
    // Write multiple registers: accept and ignore.
    if (!reply || len < 11) {
      return;
    }
    uint8_t resp[8];
    resp[0] = addr;
    resp[1] = func;
    resp[2] = frame[2];
    resp[3] = frame[3];
    resp[4] = frame[4];
    resp[5] = frame[5];
    append_crc(resp, 6);
    rs485_send(resp, sizeof(resp));
    rs485_flush_rx();
  } else if (reply) {
    send_exception(addr, func, 0x01);
  }
}

static void modbus_task(void *arg) {
  (void)arg;
  uint8_t frame[MODBUS_MAX_ADU];
  size_t len = 0;

  while (1) {
    if (len >= sizeof(frame)) {
      len = 0; // Resync after a runaway frame.
    }
    int n = rs485_recv(frame + len, sizeof(frame) - len, (uint32_t)MODBUS_FRAME_GAP_MS);
    if (n > 0) {
      len += (size_t)n;
      continue;
    }
    if (len > 0) {
      handle_frame(frame, len);
      len = 0;
    } else if (n < 0) {
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
}

void modbus_slave_start(uint8_t slave_id, bool auto_address,
                        modbus_read_fn read) {
  if (s_task) {
    return;
  }
  s_auto_address = auto_address;
  s_slave_id = auto_address ? 0 : slave_id;
  s_read = read;
  s_last_request_ms = 0;
  xTaskCreate(modbus_task, "modbus", 4096, NULL, 6, &s_task);
  if (auto_address) {
    ESP_LOGI(TAG, "Modbus RTU slave listening on automatic address");
  } else {
    ESP_LOGI(TAG, "Modbus RTU slave listening on address %u", slave_id);
  }
}

void modbus_slave_stop(void) {
  if (s_task) {
    vTaskDelete(s_task);
    s_task = NULL;
  }
}

int64_t modbus_slave_last_request_ms(void) { return s_last_request_ms; }

uint8_t modbus_slave_address(void) { return s_slave_id; }

bool modbus_slave_address_is_auto(void) { return s_auto_address; }
