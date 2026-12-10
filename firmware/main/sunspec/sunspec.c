#include "sunspec.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "modbus_crc.h"
#include "modbus_slave.h"
#include "p1.h"
#include "rs485.h"
#include "settings.h"
#include "sunspec_model.h"

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

// SunSpec manager: owns the active profile, the register lock, the Modbus slave
// and the poll task that rebuilds the registers from the latest P1 reading.
// Adding a profile is one new file plus one row in k_profiles below.

static const char *TAG = APP_LOG_TAG;

// The RS485 tuning options only exist when the transceiver service is enabled
// (currently the ESP32-S3 board). Keep the SunSpec manager compiling on the
// classic ESP32, where RS485 is compiled out, by using the same defaults.
#if CONFIG_RS485_ENABLED
#define SUNSPEC_DEFAULT_BAUD CONFIG_RS485_BAUD
#define SUNSPEC_AUTOBAUD_TIMEOUT_MS CONFIG_SUNSPEC_AUTOBAUD_TIMEOUT_MS
#define SUNSPEC_REQUEST_TIMEOUT_MS CONFIG_SUNSPEC_REQUEST_TIMEOUT_MS
#else
#define SUNSPEC_DEFAULT_BAUD 9600
#define SUNSPEC_AUTOBAUD_TIMEOUT_MS 10000
#define SUNSPEC_REQUEST_TIMEOUT_MS 15000
#endif

extern const meter_profile_t *profile_solaredge(void);
extern const meter_profile_t *profile_generic(void);
extern const meter_profile_t *profile_growatt(void);

// "none" is a real registry entry so the UI picker is data-driven; its start
// hook is NULL, which sunspec_start() treats as "no emulation".
static const meter_profile_t k_none = {
    .id = "none",
    .label = "Uit (geen omvormer)",
    .protocol = "",
    .start = NULL,
    .stop = NULL,
    .on_reading = NULL,
    .map = NULL,
};

static const meter_profile_t *(*const k_profiles[])(void) = {
    profile_solaredge,
    profile_growatt,
    profile_generic,
};

static const int k_profile_count = sizeof(k_profiles) / sizeof(k_profiles[0]);

static const meter_profile_t *s_active;
static SemaphoreHandle_t s_lock;
static char s_state[16] = "idle";
static bool s_enabled = true;
static bool s_baud_locked = false;
static bool s_modbus_started = false;
static bool s_autodetect_running = false;
static bool s_auto_id = true;
static uint8_t s_fixed_id = 2;

int sunspec_type_count(void) { return k_profile_count + 1; }

const meter_profile_t *sunspec_type_at(int index) {
  if (index == 0) {
    return &k_none;
  }
  if (index < 1 || index > k_profile_count) {
    return NULL;
  }
  return k_profiles[index - 1]();
}

const meter_profile_t *sunspec_type_by_id(const char *id) {
  if (!id) {
    return NULL;
  }
  if (strcmp(id, k_none.id) == 0) {
    return &k_none;
  }
  for (int i = 0; i < k_profile_count; i++) {
    const meter_profile_t *p = k_profiles[i]();
    if (p && p->id && strcmp(p->id, id) == 0) {
      return p;
    }
  }
  return NULL;
}

// Serial number for SunSpec Model 1, derived from the MAC (stable per device).
static void device_serial(char *out, size_t len) {
  uint8_t mac[6] = {0};
  if (esp_read_mac(mac, ESP_MAC_BASE) == ESP_OK) {
    snprintf(out, len, "OPB%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2],
             mac[3], mac[4], mac[5]);
  } else {
    snprintf(out, len, "OPB0000000000");
  }
}

void sunspec_meter_build(uint16_t *regs, const p1_reading_t *reading) {
  const char *phases = settings_get_string("sunspecPhases", "auto");
  uint16_t did;
  if (strcmp(phases, "single") == 0) {
    did = 201;
  } else if (strcmp(phases, "three") == 0) {
    did = 203;
  } else {
    did = (reading->voltage_l2_v > 1.0 || reading->voltage_l3_v > 1.0 ||
           reading->current_l2_a > 0.01 || reading->current_l3_a > 0.01)
              ? 203
              : 201;
  }

  char serial[17];
  device_serial(serial, sizeof(serial));
  uint16_t da = modbus_slave_address();
  if (da == 0) {
    da = (uint16_t)settings_get_int("sunspecId", 2);
    if (da == 0) {
      da = 2;
    }
  }
  sunspec_build(regs, reading, did, APP_NAME, APP_NAME, serial, da);
}

// Register read callback for the Modbus slave: maps a PDU address range onto the
// active profile's register file under the lock.
static bool read_registers(uint16_t addr, uint16_t qty, uint16_t *out) {
  if (!s_active || !s_active->map || !s_lock) {
    return false;
  }
  bool ok = false;
  if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
    uint16_t base = 0;
    uint16_t count = 0;
    const uint16_t *regs = s_active->map(&base, &count);
    if (regs && addr >= base &&
        (uint32_t)addr + qty <= (uint32_t)base + count) {
      memcpy(out, regs + (addr - base), (size_t)qty * sizeof(uint16_t));
      ok = true;
    }
    xSemaphoreGive(s_lock);
  }
  return ok;
}

static void sunspec_poll_task(void *arg) {
  (void)arg;
  int tick = 0;
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(250));

    if (!s_enabled) {
      snprintf(s_state, sizeof(s_state), "disabled");
      continue;
    }

    p1_reading_t r = p1_get_reading();
    int64_t now_ms = esp_timer_get_time() / 1000;
    int watchdog = settings_get_int("watchdogSec", 5);
    bool fresh = r.valid && r.last_update_ms > 0 &&
                 (now_ms - r.last_update_ms) <= (int64_t)watchdog * 1000;

    p1_reading_t out = r;
    if (!fresh) {
      // Fail-safe: report no grid flow so the inverter cannot export.
      out.power_w = 0;
    }

    int64_t last_request = modbus_slave_last_request_ms();
    bool recent = last_request > 0 &&
                  (now_ms - last_request) <= SUNSPEC_REQUEST_TIMEOUT_MS;

    if (!fresh) {
      snprintf(s_state, sizeof(s_state), "p1Error");
    } else if (!s_modbus_started) {
      snprintf(s_state, sizeof(s_state), "waiting");
    } else if (!recent) {
      snprintf(s_state, sizeof(s_state), "waiting");
    } else {
      snprintf(s_state, sizeof(s_state), "running");
    }

    if (s_lock && xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
      if (s_active && s_active->on_reading) {
        s_active->on_reading(&out);
      }
      xSemaphoreGive(s_lock);
    }

    if (tick++ % 20 == 0) {
      ESP_LOGI(TAG, "SunSpec %s: %.0f W (%s)", s_active ? s_active->id : "-",
               out.power_w, s_state);
    }
  }
}

static void start_modbus(void) {
  if (!s_enabled || s_modbus_started || !s_baud_locked || !s_active) {
    return;
  }
  modbus_slave_start(s_auto_id ? 0 : s_fixed_id, s_auto_id, read_registers);
  s_modbus_started = true;
}

static void stop_modbus(void) {
  if (!s_modbus_started) {
    return;
  }
  modbus_slave_stop();
  s_modbus_started = false;
}

static uint32_t frame_gap_ms(uint32_t baud) {
  // 3.5 Modbus character times, with a 5 ms floor.
  uint32_t gap = (uint32_t)((3.5 * 11 * 1000) / baud);
  return gap < 5 ? 5 : gap;
}

// Configure a candidate baud rate and wait for a complete frame with a valid
// Modbus CRC. The UART auto-baud counters can be misled by an RS485
// transceiver's edge shape; this check makes sure the rate really carries the
// inverter's protocol before we lock it.
static bool probe_modbus_frame(uint32_t baud) {
  if (rs485_set_baudrate(baud) != ESP_OK) {
    return false;
  }
  rs485_flush_rx();

  uint8_t frame[256];
  size_t len = 0;
  uint32_t gap = frame_gap_ms(baud);
  int64_t deadline = esp_timer_get_time() / 1000 + 1200;

  while (esp_timer_get_time() / 1000 < deadline) {
    int n = rs485_recv(frame + len, sizeof(frame) - len, gap);
    if (n > 0) {
      len += (size_t)n;
      if (len >= sizeof(frame)) {
        len = 0;
      }
      continue;
    }
    if (len > 0) {
      if (len >= 4) {
        uint16_t crc = modbus_crc16(frame, len - 2);
        uint16_t rx_crc = (uint16_t)(frame[len - 2] | (frame[len - 1] << 8));
        if (crc == rx_crc) {
          return true;
        }
      }
      len = 0;
    }
  }
  return false;
}

static void sunspec_autodetect_task(void *arg) {
  (void)arg;
  while (!s_baud_locked) {
    if (!s_enabled) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    uint32_t hint =
        rs485_detect_baudrate(SUNSPEC_AUTOBAUD_TIMEOUT_MS);

    // Try the measured value first, then the standard Modbus rates. A real
    // Modbus frame with a valid CRC must confirm the rate before it is locked.
    uint32_t candidates[] = {hint, 9600, 19200, 38400, 57600, 115200, 4800,
                             2400, 1200};
    bool locked = false;
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
      uint32_t baud = candidates[i];
      if (baud == 0) {
        continue;
      }
      bool duplicate = false;
      for (size_t j = 0; j < i; j++) {
        if (candidates[j] == baud) {
          duplicate = true;
          break;
        }
      }
      if (duplicate) {
        continue;
      }

      if (probe_modbus_frame(baud)) {
        s_baud_locked = true;
        locked = true;
        ESP_LOGI(TAG, "RS485 baud %u confirmed by Modbus frame, %s parity",
                 (unsigned)baud, rs485_get_even_parity() ? "even" : "none");
        if (s_enabled) {
          start_modbus();
        }
        break;
      }
    }

    if (!locked) {
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
  s_autodetect_running = false;
  vTaskDelete(NULL);
}

static void start_autodetect(void) {
  if (s_autodetect_running || s_baud_locked || !s_active) {
    return;
  }
  s_autodetect_running = true;
  if (xTaskCreate(sunspec_autodetect_task, "sunspec_baud", 3072, NULL, 3,
                  NULL) != pdPASS) {
    s_autodetect_running = false;
  }
}

void sunspec_start(void) {
  const char *parity = settings_get_string("sunspecParity", "none");
  uint32_t configured_baud = (uint32_t)settings_get_int("sunspecBaud", 0);
  rs485_start(configured_baud > 0 ? configured_baud : SUNSPEC_DEFAULT_BAUD,
              strcmp(parity, "even") == 0);

  const char *type = settings_get_string("sunspecType", "solaredge");
  const meter_profile_t *profile = sunspec_type_by_id(type);
  if (!profile) {
    ESP_LOGW(TAG, "Unknown SunSpec type '%s', falling back to 'solaredge'",
             type);
    profile = sunspec_type_by_id("solaredge");
  }

  if (!profile || !profile->start || !profile->on_reading || !profile->map) {
    ESP_LOGI(TAG, "SunSpec output disabled (type '%s'); RS485 left idle",
             type);
    return;
  }

  s_lock = xSemaphoreCreateMutex();
  if (!s_lock) {
    ESP_LOGE(TAG, "Failed to create register mutex; RS485 left idle");
    return;
  }

  if (!profile->start(settings_get_active())) {
    ESP_LOGE(TAG, "Failed to start SunSpec profile '%s'; RS485 left idle",
             profile->id);
    return;
  }

  s_active = profile;
  uint8_t configured_id = (uint8_t)settings_get_int("sunspecId", 0);
  s_auto_id = configured_id == 0;
  s_fixed_id = s_auto_id ? 2 : configured_id;
  p1_reading_t r = p1_get_reading();
  profile->on_reading(&r);

  xTaskCreate(sunspec_poll_task, "sunspec", 4096, NULL, 4, NULL);
  if (configured_baud > 0) {
    if (rs485_set_baudrate(configured_baud) == ESP_OK) {
      s_baud_locked = true;
      start_modbus();
    } else {
      start_autodetect();
    }
  } else {
    start_autodetect();
  }

  ESP_LOGI(TAG, "SunSpec output: %s (Modbus address %s, baud %s)",
           profile->label, s_auto_id ? "automatic" : "fixed",
           configured_baud > 0 ? "fixed" : "automatic");
}

void sunspec_set_enabled(bool enabled) {
  if (!s_active || s_enabled == enabled) {
    return;
  }
  s_enabled = enabled;
  if (!enabled) {
    stop_modbus();
    snprintf(s_state, sizeof(s_state), "disabled");
  } else if (s_baud_locked) {
    start_modbus();
  } else {
    // The auto-baud task may have exited after a lock; restart detection if it
    // is still waiting.
    start_autodetect();
  }
}

cJSON *sunspec_snapshot_json(void) {
  cJSON *o = cJSON_CreateObject();
  const char *type = settings_get_string("sunspecType", "solaredge");
  cJSON_AddBoolToObject(o, "active", s_active != NULL);
  cJSON_AddStringToObject(o, "type", type);
  cJSON_AddStringToObject(o, "label",
                          s_active && s_active->label ? s_active->label : "");
  cJSON_AddStringToObject(
      o, "protocol", s_active && s_active->protocol ? s_active->protocol : "");
  uint8_t slave_id = modbus_slave_address();
  if (slave_id == 0 && !s_auto_id) {
    slave_id = s_fixed_id;
  }
  cJSON_AddNumberToObject(o, "slave_id", slave_id);
  cJSON_AddBoolToObject(o, "auto_id", s_auto_id);
  cJSON_AddNumberToObject(o, "baud", rs485_get_baudrate());
  cJSON_AddStringToObject(o, "parity",
                          rs485_get_even_parity() ? "even" : "none");
  cJSON_AddStringToObject(o, "state",
                          (s_enabled && s_active) ? s_state : "disabled");

  int64_t last = modbus_slave_last_request_ms();
  double age_ms = -1;
  if (last > 0) {
    int64_t now_ms = esp_timer_get_time() / 1000;
    int64_t age = now_ms - last;
    age_ms = age > 0 ? (double)age : 0;
  }
  cJSON_AddNumberToObject(o, "last_request_age_ms", age_ms);
  return o;
}
