#include "commands.h"

#include "wifi.h"

// `wifi_scan` — list nearby Wi-Fi networks for the SSID picker.

void cmd_wifi_scan(command_ctx_t *ctx) {
  (void)ctx->params;

  static wifi_ap_t aps[WIFI_SCAN_MAX];
  int count = wifi_scan(aps, WIFI_SCAN_MAX);

  cJSON *result = cJSON_CreateObject();
  cJSON *networks = cJSON_AddArrayToObject(result, "networks");
  for (int i = 0; i < count; i++) {
    cJSON *network = cJSON_CreateObject();
    cJSON_AddStringToObject(network, "ssid", aps[i].ssid);
    cJSON_AddNumberToObject(network, "rssi", aps[i].rssi);
    cJSON_AddBoolToObject(network, "secure", aps[i].secure);
    cJSON_AddItemToArray(networks, network);
  }

  cmd_result(ctx, result);
}
