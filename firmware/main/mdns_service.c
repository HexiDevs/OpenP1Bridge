#include "mdns_service.h"

#include "app_config.h"
#include "settings.h"

#include "esp_log.h"
#include "mdns.h"

static const char *TAG = APP_LOG_TAG;

void mdns_service_start(void) {
  const char *hostname = settings_get_string("hostname", APP_HOSTNAME_DEFAULT);
  const char *name = settings_get_string("name", APP_NAME);

  mdns_init();
  mdns_hostname_set(hostname);
  mdns_instance_name_set(name);

  mdns_txt_item_t http_txt[] = {
      {"path", "/"},
  };
  mdns_service_add(APP_NAME " Web", "_http", "_tcp", 80, http_txt,
                   sizeof(http_txt) / sizeof(http_txt[0]));

  ESP_LOGI(TAG, "mDNS started: http://%s.local", hostname);
}
