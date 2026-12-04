#include "power_input.h"

#include <stdbool.h>

#include "app_config.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define POWER_INPUT_ADC_GPIO CONFIG_POWER_INPUT_ADC_GPIO
#define POWER_INPUT_THRESHOLD_MV CONFIG_POWER_INPUT_THRESHOLD_MV
#define POWER_INPUT_HYSTERESIS_MV CONFIG_POWER_INPUT_HYSTERESIS_MV

#define POWER_INPUT_SAMPLE_MS 2000
#define POWER_INPUT_AVG_SAMPLES 8
// The USB_ADC divider uses two equal 5.1k resistors, so the ADC pin sees half
// of USB VBUS. Multiply by this to report the real USB-C voltage.
#define POWER_INPUT_DIVIDER_RATIO 2

static const char *TAG = "PowerInput";

typedef struct {
  bool valid;
  bool usb_present;
  int usb_voltage_mv;
  const char *source;
} power_input_state_t;

static SemaphoreHandle_t s_lock;
static power_input_state_t s_state = {
    .valid = false,
    .usb_present = false,
    .usb_voltage_mv = 0,
    .source = "unknown",
};

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static adc_channel_t s_channel;
static bool s_ready;

static bool power_input_read_mv(int *out_mv) {
  if (!s_ready) {
    return false;
  }

  int total = 0;
  int samples = 0;
  for (int i = 0; i < POWER_INPUT_AVG_SAMPLES; i++) {
    int raw = 0;
    if (adc_oneshot_read(s_adc, s_channel, &raw) == ESP_OK) {
      total += raw;
      samples++;
    }
  }
  if (samples == 0) {
    return false;
  }

  int raw = total / samples;
  int mv = 0;
  esp_err_t err;
  if (s_cali) {
    err = adc_cali_chan_raw_to_voltage(s_cali, s_channel, raw, &mv);
  } else {
    // Conservative fallback: 12 dB attenuation is roughly 3.1 V full scale on
    // the ESP32-S3. Only used when eFuse calibration is unavailable.
    mv = raw * 3100 / 4095;
    err = ESP_OK;
  }
  if (err != ESP_OK) {
    return false;
  }

  *out_mv = mv;
  return true;
}

static bool power_input_init(void) {
  adc_unit_t unit;
  esp_err_t err =
      adc_oneshot_io_to_channel(POWER_INPUT_ADC_GPIO, &unit, &s_channel);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "GPIO%d is not an ADC input: %s", POWER_INPUT_ADC_GPIO,
             esp_err_to_name(err));
    return false;
  }

  adc_oneshot_unit_init_cfg_t init_cfg = {
      .unit_id = unit,
      .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
      .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  err = adc_oneshot_new_unit(&init_cfg, &s_adc);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to create ADC unit: %s", esp_err_to_name(err));
    return false;
  }

  adc_oneshot_chan_cfg_t chan_cfg = {
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  err = adc_oneshot_config_channel(s_adc, s_channel, &chan_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to configure ADC channel: %s", esp_err_to_name(err));
    return false;
  }

  // ESP32-S3 uses curve-fitting calibration; the classic ESP32 only has
  // line-fitting. Compile the matching scheme for the selected target.
  esp_err_t cali_err = ESP_ERR_NOT_SUPPORTED;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
  adc_cali_curve_fitting_config_t cali_cfg = {
      .unit_id = unit,
      .chan = s_channel,
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  cali_err = adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
  adc_cali_line_fitting_config_t cali_cfg = {
      .unit_id = unit,
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
#if CONFIG_IDF_TARGET_ESP32
      .default_vref = 1100,
#endif
  };
  cali_err = adc_cali_create_scheme_line_fitting(&cali_cfg, &s_cali);
#endif

  if (cali_err == ESP_OK) {
    ESP_LOGI(TAG, "ADC calibration enabled");
  } else {
    s_cali = NULL;
    ESP_LOGW(TAG, "ADC calibration unavailable, using raw estimate");
  }

  s_ready = true;
  return true;
}

static void power_input_update(void) {
  int adc_mv = 0;
  if (!power_input_read_mv(&adc_mv)) {
    return;
  }

  // The divider is 1:1, so the real USB-C voltage is twice the ADC reading.
  int usb_voltage_mv = adc_mv * POWER_INPUT_DIVIDER_RATIO;

  // Thresholding stays on the ADC pin voltage, matching the Kconfig help text.
  bool usb_present = s_state.usb_present;
  if (adc_mv >= POWER_INPUT_THRESHOLD_MV + POWER_INPUT_HYSTERESIS_MV) {
    usb_present = true;
  } else if (adc_mv <= POWER_INPUT_THRESHOLD_MV - POWER_INPUT_HYSTERESIS_MV) {
    usb_present = false;
  }

  bool changed = !s_state.valid || usb_present != s_state.usb_present;
  const char *source = usb_present ? "usb_c" : "p1";

  if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    s_state.valid = true;
    s_state.usb_present = usb_present;
    s_state.usb_voltage_mv = usb_voltage_mv;
    s_state.source = source;
    xSemaphoreGive(s_lock);
  }

  if (changed) {
    ESP_LOGI(TAG, "Power input: %s (USB %d mV, ADC %d mV)",
             usb_present ? "USB-C" : "P1/external", usb_voltage_mv, adc_mv);
  }
}

static void power_input_task(void *arg) {
  (void)arg;
  while (1) {
    power_input_update();
    vTaskDelay(pdMS_TO_TICKS(POWER_INPUT_SAMPLE_MS));
  }
}

void power_input_start(void) {
  if (s_lock) {
    return;
  }

  s_lock = xSemaphoreCreateMutex();
  if (!s_lock) {
    ESP_LOGE(TAG, "Failed to create state mutex");
    return;
  }

  if (!power_input_init()) {
    return;
  }

  // Populate the cache before the first status push.
  power_input_update();
  xTaskCreate(power_input_task, "power_input", 3072, NULL, 4, NULL);
}

cJSON *power_input_snapshot_json(void) {
  power_input_state_t state = {
      .valid = false,
      .usb_present = false,
      .usb_voltage_mv = 0,
      .source = "unknown",
  };

  if (s_lock && xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    state = s_state;
    xSemaphoreGive(s_lock);
  }

  cJSON *o = cJSON_CreateObject();
  cJSON_AddBoolToObject(o, "valid", state.valid);
  cJSON_AddStringToObject(o, "source",
                          state.source ? state.source : "unknown");
  cJSON_AddBoolToObject(o, "usb_present", state.usb_present);
  cJSON_AddNumberToObject(o, "usb_voltage_mv", state.usb_voltage_mv);
  return o;
}
