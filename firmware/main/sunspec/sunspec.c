#include "sunspec.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "modbus_slave.h"
#include "mqtt.h"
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
  uint16_t da = (uint16_t)settings_get_int("sunspecId", 2);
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

    p1_reading_t r = p1_get_reading();
    int64_t now_ms = esp_timer_get_time() / 1000;
    int watchdog = settings_get_int("watchdogSec", 5);
    bool fresh = r.valid && r.last_update_ms > 0 &&
                 (now_ms - r.last_update_ms) <= (int64_t)watchdog * 1000;
    bool activated = mqtt_is_activated();

    p1_reading_t out = r;
    if (!fresh || !activated) {
      // Fail-safe: report no grid flow so the inverter cannot export.
      out.power_w = 0;
    }

    if (!fresh) {
      snprintf(s_state, sizeof(s_state), "p1Error");
    } else if (!activated) {
      snprintf(s_state, sizeof(s_state), "disabled");
    } else if (modbus_slave_request_count() == 0) {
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

void sunspec_start(void) {
  uint32_t baud = (uint32_t)settings_get_int("sunspecBaud", 9600);
  const char *parity = settings_get_string("sunspecParity", "none");
  rs485_start(baud, strcmp(parity, "even") == 0);

  const char *type = settings_get_string("sunspecType", "solaredge");
  const meter_profile_t *profile = sunspec_type_by_id(type);
  if (!profile) {
    ESP_LOGW(TAG, "Unknown SunSpec type '%s', falling back to 'solaredge'",
             type);
    profile = sunspec_type_by_id("solaredge");
  }

  if (!profile || !profile->start || !profile->on_reading || !profile->map) {
    ESP_LOGI(TAG, "SunSpec output disabled (type '%s')", type);
    rs485_start_hello();
    return;
  }

  s_lock = xSemaphoreCreateMutex();
  if (!s_lock) {
    ESP_LOGE(TAG, "Failed to create register mutex");
    rs485_start_hello();
    return;
  }

  if (!profile->start(settings_get_active())) {
    ESP_LOGE(TAG, "Failed to start SunSpec profile '%s'", profile->id);
    rs485_start_hello();
    return;
  }

  s_active = profile;
  p1_reading_t r = p1_get_reading();
  profile->on_reading(&r);

  uint8_t addr = (uint8_t)settings_get_int("sunspecId", 2);
  if (addr < 1) {
    addr = 2;
  }
  modbus_slave_start(addr, read_registers);
  xTaskCreate(sunspec_poll_task, "sunspec", 4096, NULL, 4, NULL);

  ESP_LOGI(TAG, "SunSpec output: %s (Modbus addr %u)", profile->label, addr);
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
  cJSON_AddNumberToObject(o, "slave_id", settings_get_int("sunspecId", 2));
  cJSON_AddStringToObject(o, "state", s_active ? s_state : "disabled");
  cJSON_AddNumberToObject(o, "requests",
                          (double)modbus_slave_request_count());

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
