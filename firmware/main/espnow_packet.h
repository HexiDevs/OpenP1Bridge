#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "p1_source.h"

// ESP-NOW wire protocol shared by the meter (TX) and inverter (RX) nodes.
// The packet is deliberately small: a parsed P1 reading is forwarded instead of
// a raw DSMR telegram, so it always fits in one ESP-NOW frame (max 250 bytes).

#define ESPNOW_PACKET_MAGIC 0x5031424EU // "P1BN"
#define ESPNOW_PACKET_VERSION 1
#define ESPNOW_PACKET_MAX_SIZE 128

typedef enum {
  ESPNOW_PKT_P1 = 1,
  ESPNOW_PKT_PAIR_ANNOUNCE = 2,
  ESPNOW_PKT_PAIR_RESPONSE = 3,
  ESPNOW_PKT_PAIR_CONFIRM = 4,
} espnow_packet_type_t;

typedef enum {
  ESPNOW_ROLE_NONE = 0,
  ESPNOW_ROLE_METER = 1,
  ESPNOW_ROLE_INVERTER = 2,
} espnow_role_t;

typedef struct __attribute__((packed)) {
  int32_t power_w;
  uint32_t energy_import_wh;
  uint32_t energy_export_wh;
  uint32_t gas_m3_x1000;
  uint16_t voltage_l1_dv; // 0.1 V
  uint16_t voltage_l2_dv;
  uint16_t voltage_l3_dv;
  uint16_t current_l1_ca; // 0.01 A
  uint16_t current_l2_ca;
  uint16_t current_l3_ca;
  uint32_t source_uptime_ms;
} espnow_p1_payload_t;

typedef struct __attribute__((packed)) {
  uint8_t mac[6];
  uint8_t target_mac[6];
  uint32_t nonce;
  uint8_t key[16];
} espnow_pair_payload_t;

typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint8_t version;
  uint8_t type;
  uint8_t role;
  uint8_t flags; // bit0 = P1 reading valid
  uint16_t seq;
  union {
    espnow_p1_payload_t p1;
    espnow_pair_payload_t pair;
  } u;
  uint16_t crc;
} espnow_packet_t;

void espnow_packet_init_p1(espnow_packet_t *pkt, espnow_role_t role,
                           uint16_t seq, const p1_reading_t *reading,
                           uint32_t source_uptime_ms);

void espnow_packet_init_pair_announce(espnow_packet_t *pkt, espnow_role_t role,
                                      const uint8_t mac[6], uint32_t nonce,
                                      bool has_p1);

void espnow_packet_init_pair_response(espnow_packet_t *pkt, espnow_role_t role,
                                      const uint8_t mac[6],
                                      const uint8_t target_mac[6],
                                      uint32_t nonce, const uint8_t key[16]);

void espnow_packet_init_pair_confirm(espnow_packet_t *pkt, espnow_role_t role,
                                     const uint8_t mac[6],
                                     const uint8_t target_mac[6],
                                     uint32_t nonce);

// Validate magic/version/length/CRC and copy the packet out.
bool espnow_packet_decode(const void *data, size_t len, espnow_packet_t *out);

// Convert a decoded P1 packet into the source-agnostic reading shape.
bool espnow_packet_decode_p1(const espnow_packet_t *pkt, p1_reading_t *out);

const char *espnow_role_name(espnow_role_t role);
espnow_role_t espnow_role_from_string(const char *role);
