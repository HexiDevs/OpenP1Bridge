#include "espnow_packet.h"

#include <math.h>
#include <string.h>

// CRC-16/CCITT-FALSE. Small enough for the fixed-size packets and easy to
// reproduce in the host test.
static uint16_t crc16_ccitt(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= (uint16_t)data[i] << 8;
    for (int bit = 0; bit < 8; bit++) {
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
                           : (uint16_t)(crc << 1);
    }
  }
  return crc;
}

static uint16_t to_u16(double value) {
  if (value <= 0.0) {
    return 0;
  }
  if (value >= 65535.0) {
    return UINT16_MAX;
  }
  return (uint16_t)lround(value);
}

static uint32_t to_u32(double value) {
  if (value <= 0.0) {
    return 0;
  }
  if (value >= 4294967295.0) {
    return UINT32_MAX;
  }
  return (uint32_t)llround(value);
}

static int32_t to_i32(double value) {
  if (value <= -2147483648.0) {
    return INT32_MIN;
  }
  if (value >= 2147483647.0) {
    return INT32_MAX;
  }
  return (int32_t)lround(value);
}

static void finalize(espnow_packet_t *pkt) {
  pkt->magic = ESPNOW_PACKET_MAGIC;
  pkt->version = ESPNOW_PACKET_VERSION;
  pkt->crc = crc16_ccitt((const uint8_t *)pkt,
                         offsetof(espnow_packet_t, crc));
}

void espnow_packet_init_p1(espnow_packet_t *pkt, espnow_role_t role,
                           uint16_t seq, const p1_reading_t *reading,
                           uint32_t source_uptime_ms) {
  if (!pkt || !reading) {
    return;
  }

  memset(pkt, 0, sizeof(*pkt));
  pkt->type = ESPNOW_PKT_P1;
  pkt->role = (uint8_t)role;
  pkt->flags = reading->valid ? 1 : 0;
  pkt->seq = seq;

  pkt->u.p1.power_w = to_i32(reading->power_w);
  pkt->u.p1.energy_import_wh = to_u32(reading->energy_import_kwh * 1000.0);
  pkt->u.p1.energy_export_wh = to_u32(reading->energy_export_kwh * 1000.0);
  pkt->u.p1.gas_m3_x1000 = to_u32(reading->gas_m3 * 1000.0);
  pkt->u.p1.voltage_l1_dv = to_u16(reading->voltage_v * 10.0);
  pkt->u.p1.voltage_l2_dv = to_u16(reading->voltage_l2_v * 10.0);
  pkt->u.p1.voltage_l3_dv = to_u16(reading->voltage_l3_v * 10.0);
  pkt->u.p1.current_l1_ca = to_u16(reading->current_a * 100.0);
  pkt->u.p1.current_l2_ca = to_u16(reading->current_l2_a * 100.0);
  pkt->u.p1.current_l3_ca = to_u16(reading->current_l3_a * 100.0);
  pkt->u.p1.source_uptime_ms = source_uptime_ms;

  finalize(pkt);
}

void espnow_packet_init_pair_announce(espnow_packet_t *pkt, espnow_role_t role,
                                      const uint8_t mac[6], uint32_t nonce,
                                      bool has_p1) {
  if (!pkt || !mac) {
    return;
  }

  memset(pkt, 0, sizeof(*pkt));
  pkt->type = ESPNOW_PKT_PAIR_ANNOUNCE;
  pkt->role = (uint8_t)role;
  // bit1 advertises whether this node saw local P1 data during detection.
  pkt->flags = has_p1 ? 0x02 : 0;
  memcpy(pkt->u.pair.mac, mac, 6);
  pkt->u.pair.nonce = nonce;

  finalize(pkt);
}

void espnow_packet_init_pair_response(espnow_packet_t *pkt, espnow_role_t role,
                                      const uint8_t mac[6],
                                      const uint8_t target_mac[6],
                                      uint32_t nonce, const uint8_t key[16]) {
  if (!pkt || !mac || !target_mac || !key) {
    return;
  }

  memset(pkt, 0, sizeof(*pkt));
  pkt->type = ESPNOW_PKT_PAIR_RESPONSE;
  pkt->role = (uint8_t)role;
  memcpy(pkt->u.pair.mac, mac, 6);
  memcpy(pkt->u.pair.target_mac, target_mac, 6);
  pkt->u.pair.nonce = nonce;
  memcpy(pkt->u.pair.key, key, 16);

  finalize(pkt);
}

void espnow_packet_init_pair_confirm(espnow_packet_t *pkt, espnow_role_t role,
                                     const uint8_t mac[6],
                                     const uint8_t target_mac[6],
                                     uint32_t nonce) {
  if (!pkt || !mac || !target_mac) {
    return;
  }

  memset(pkt, 0, sizeof(*pkt));
  pkt->type = ESPNOW_PKT_PAIR_CONFIRM;
  pkt->role = (uint8_t)role;
  memcpy(pkt->u.pair.mac, mac, 6);
  memcpy(pkt->u.pair.target_mac, target_mac, 6);
  pkt->u.pair.nonce = nonce;

  finalize(pkt);
}

bool espnow_packet_decode(const void *data, size_t len, espnow_packet_t *out) {
  if (!data || !out || len != sizeof(espnow_packet_t)) {
    return false;
  }

  const espnow_packet_t *pkt = (const espnow_packet_t *)data;
  if (pkt->magic != ESPNOW_PACKET_MAGIC ||
      pkt->version != ESPNOW_PACKET_VERSION) {
    return false;
  }

  uint16_t expected = crc16_ccitt((const uint8_t *)data,
                                  offsetof(espnow_packet_t, crc));
  if (pkt->crc != expected) {
    return false;
  }

  memcpy(out, data, sizeof(*out));
  return true;
}

bool espnow_packet_decode_p1(const espnow_packet_t *pkt, p1_reading_t *out) {
  if (!pkt || !out || pkt->type != ESPNOW_PKT_P1) {
    return false;
  }

  memset(out, 0, sizeof(*out));
  out->valid = (pkt->flags & 0x01) != 0;
  out->power_w = pkt->u.p1.power_w;
  out->energy_import_kwh = pkt->u.p1.energy_import_wh / 1000.0;
  out->energy_export_kwh = pkt->u.p1.energy_export_wh / 1000.0;
  out->gas_m3 = pkt->u.p1.gas_m3_x1000 / 1000.0;
  out->voltage_v = pkt->u.p1.voltage_l1_dv / 10.0;
  out->voltage_l2_v = pkt->u.p1.voltage_l2_dv / 10.0;
  out->voltage_l3_v = pkt->u.p1.voltage_l3_dv / 10.0;
  out->current_a = pkt->u.p1.current_l1_ca / 100.0;
  out->current_l2_a = pkt->u.p1.current_l2_ca / 100.0;
  out->current_l3_a = pkt->u.p1.current_l3_ca / 100.0;
  // last_update_ms is stamped by the P1 manager when the sink is called.
  return true;
}

const char *espnow_role_name(espnow_role_t role) {
  switch (role) {
  case ESPNOW_ROLE_METER:
    return "meter";
  case ESPNOW_ROLE_INVERTER:
    return "inverter";
  case ESPNOW_ROLE_NONE:
  default:
    return "none";
  }
}

espnow_role_t espnow_role_from_string(const char *role) {
  if (!role) {
    return ESPNOW_ROLE_NONE;
  }
  if (strcmp(role, "meter") == 0) {
    return ESPNOW_ROLE_METER;
  }
  if (strcmp(role, "inverter") == 0) {
    return ESPNOW_ROLE_INVERTER;
  }
  return ESPNOW_ROLE_NONE;
}
