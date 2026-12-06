#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "espnow_packet.h"
#include "p1_source.h"

// Low-level ESP-NOW Long Range link used by the detached two-node setup.
//
// The meter node parses P1 locally and sends compact packets; the inverter node
// receives them and feeds the normal P1 manager. Pairing is button-driven: both
// nodes broadcast a discovery frame, the meter answers with a freshly generated
// key, and both store the peer MAC + key in NVS.

typedef struct {
  bool active;
  bool paired;
  bool pairing;
  espnow_role_t role;
  uint8_t peer_mac[6];
  char peer_str[18];
  uint8_t channel;
  int8_t rssi;
  uint32_t tx_count;
  uint32_t tx_fail;
  uint32_t rx_count;
  int64_t last_rx_ms;
  int64_t last_tx_ms;
  bool last_tx_ok;
} espnow_status_t;

// Bring up Wi-Fi in station mode with the Espressif Long Range protocol, then
// initialise ESP-NOW on the configured channel. `start_pairing` forces the
// pairing window even when a peer is already stored.
esp_err_t espnow_link_init(espnow_role_t role, bool start_pairing, bool has_p1);

// Update the operational role at runtime. The dynamic P1 source uses this to
// switch between meter (local P1 is fresh) and inverter (receiving from peer)
// without re-pairing.
void espnow_link_set_role(espnow_role_t role);

void espnow_link_start_pairing(void);
void espnow_link_stop_pairing(void);

bool espnow_link_is_active(void);
bool espnow_link_is_pairing(void);
bool espnow_link_has_peer(void);
espnow_status_t espnow_link_get_status(void);

// Send the latest P1 reading to the paired peer. Returns an error when there is
// no peer or the link is not active.
esp_err_t espnow_link_send_p1(const p1_reading_t *reading);

// Register the receiver-side sink. The inverter P1 source plugin uses this.
void espnow_link_set_p1_sink(p1_sink_fn sink);
