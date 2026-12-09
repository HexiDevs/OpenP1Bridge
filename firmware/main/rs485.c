#include "rs485.h"

#include "app_config.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if CONFIG_RS485_ENABLED

#define RS485_UART_PORT ((uart_port_t)CONFIG_RS485_UART_PORT)
#define RS485_TX_GPIO CONFIG_RS485_TX_GPIO
#define RS485_RX_GPIO CONFIG_RS485_RX_GPIO
#define RS485_CON_GPIO CONFIG_RS485_CON_GPIO

#define RS485_RX_BUF_SIZE 512
#define RS485_TX_BUF_SIZE 0
// Give the module time to enter transmit mode before the first start bit.
#define RS485_DIR_SETTLE_US 50
// Keep CON low briefly after the last stop bit so the module has driven the
// final bit onto the bus before it releases it.
#define RS485_RELEASE_DELAY_US 100
#define RS485_TX_DONE_TIMEOUT_MS 1000
#define RS485_HELLO_MS 5000

static const char *TAG = APP_LOG_TAG;
static SemaphoreHandle_t s_tx_lock;
static TaskHandle_t s_hello_task;
static bool s_started;

// TD301D485H-E: CON low = transmit, CON high = receive.
static void rs485_set_transmit(bool transmit) {
  gpio_set_level(RS485_CON_GPIO, transmit ? 0 : 1);
}

esp_err_t rs485_send(const void *data, size_t len) {
  if (!data || len == 0) {
    return ESP_ERR_INVALID_ARG;
  }
  if (!s_started || !s_tx_lock) {
    return ESP_ERR_INVALID_STATE;
  }
  if (xSemaphoreTake(s_tx_lock, portMAX_DELAY) != pdTRUE) {
    return ESP_ERR_TIMEOUT;
  }

  rs485_set_transmit(true);
  esp_rom_delay_us(RS485_DIR_SETTLE_US);

  int written = uart_write_bytes(RS485_UART_PORT, data, len);
  esp_err_t err = ESP_OK;
  if (written < 0 || (size_t)written != len) {
    ESP_LOGW(TAG, "TX write failed (%d/%u bytes)", written, (unsigned)len);
    err = ESP_FAIL;
  } else {
    err = uart_wait_tx_done(RS485_UART_PORT,
                            pdMS_TO_TICKS(RS485_TX_DONE_TIMEOUT_MS));
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "TX wait failed: %s", esp_err_to_name(err));
    }
  }

  esp_rom_delay_us(RS485_RELEASE_DELAY_US);
  rs485_set_transmit(false);
  xSemaphoreGive(s_tx_lock);
  return err;
}

int rs485_recv(void *data, size_t len, uint32_t timeout_ms) {
  if (!s_started || !data || len == 0) {
    return -1;
  }
  TickType_t ticks = pdMS_TO_TICKS(timeout_ms);
  if (ticks == 0) {
    ticks = 1;
  }
  return uart_read_bytes(RS485_UART_PORT, data, len, ticks);
}

void rs485_flush_rx(void) {
  if (s_started) {
    uart_flush_input(RS485_UART_PORT);
  }
}

static void rs485_hello_task(void *arg) {
  (void)arg;
  static const char message[] = "Hello World\r\n";
  while (1) {
    if (rs485_send(message, sizeof(message) - 1) == ESP_OK) {
      ESP_LOGI(TAG, "TX: Hello World");
    }
    vTaskDelay(pdMS_TO_TICKS(RS485_HELLO_MS));
  }
}

void rs485_start_hello(void) {
  if (!s_started || s_hello_task) {
    return;
  }
  xTaskCreate(rs485_hello_task, "rs485_hello", 3072, NULL, 4, &s_hello_task);
  ESP_LOGI(TAG, "RS485 hello-world heartbeat started");
}

void rs485_start(uint32_t baud, bool even_parity) {
  if (s_started) {
    return;
  }
  if (baud == 0) {
    baud = 9600;
  }

  s_tx_lock = xSemaphoreCreateMutex();
  if (!s_tx_lock) {
    ESP_LOGE(TAG, "Failed to create TX mutex");
    return;
  }

  gpio_config_t con_cfg = {
      .pin_bit_mask = 1ULL << RS485_CON_GPIO,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  esp_err_t err = gpio_config(&con_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to configure CON GPIO%d: %s", RS485_CON_GPIO,
             esp_err_to_name(err));
    return;
  }
  // Idle in receive mode.
  rs485_set_transmit(false);

  uart_config_t uart_cfg = {
      .baud_rate = (int)baud,
      .data_bits = UART_DATA_8_BITS,
      .parity = even_parity ? UART_PARITY_EVEN : UART_PARITY_DISABLE,
      .stop_bits = UART_STOP_BITS_1,
      .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
      .source_clk = UART_SCLK_DEFAULT,
  };

  err = uart_driver_install(RS485_UART_PORT, RS485_RX_BUF_SIZE,
                            RS485_TX_BUF_SIZE, 0, NULL, 0);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to install UART%d: %s", RS485_UART_PORT,
             esp_err_to_name(err));
    return;
  }

  err = uart_param_config(RS485_UART_PORT, &uart_cfg);
  if (err == ESP_OK) {
    err = uart_set_pin(RS485_UART_PORT, RS485_TX_GPIO, RS485_RX_GPIO,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to configure UART%d: %s", RS485_UART_PORT,
             esp_err_to_name(err));
    uart_driver_delete(RS485_UART_PORT);
    return;
  }

  s_started = true;
  ESP_LOGI(TAG, "RS485 ready on UART%d (TX=%d RX=%d CON=%d, %u baud, %s parity)",
           RS485_UART_PORT, RS485_TX_GPIO, RS485_RX_GPIO, RS485_CON_GPIO,
           (unsigned)baud, even_parity ? "even" : "none");
}

void rs485_stop(void) {
  if (s_hello_task) {
    vTaskDelete(s_hello_task);
    s_hello_task = NULL;
  }
  if (s_started) {
    uart_driver_delete(RS485_UART_PORT);
    s_started = false;
  }
}

#else // CONFIG_RS485_ENABLED

static const char *TAG = APP_LOG_TAG;

void rs485_start(uint32_t baud, bool even_parity) {
  (void)baud;
  (void)even_parity;
  ESP_LOGI(TAG, "RS485 service disabled");
}

void rs485_start_hello(void) {}
void rs485_stop(void) {}

esp_err_t rs485_send(const void *data, size_t len) {
  (void)data;
  (void)len;
  return ESP_ERR_NOT_SUPPORTED;
}

int rs485_recv(void *data, size_t len, uint32_t timeout_ms) {
  (void)data;
  (void)len;
  (void)timeout_ms;
  return -1;
}

void rs485_flush_rx(void) {}

#endif // CONFIG_RS485_ENABLED
