#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "espnow_packet.h"

static void test_p1_roundtrip(void) {
  p1_reading_t in = {0};
  in.valid = true;
  in.power_w = -1234.0;
  in.energy_import_kwh = 1234.567;
  in.energy_export_kwh = 89.012;
  in.gas_m3 = 456.789;
  in.voltage_v = 230.1;
  in.voltage_l2_v = 229.4;
  in.voltage_l3_v = 231.2;
  in.current_a = 5.25;
  in.current_l2_a = 4.10;
  in.current_l3_a = 6.00;

  espnow_packet_t packet;
  espnow_packet_init_p1(&packet, ESPNOW_ROLE_METER, 42, &in, 123456);

  assert(packet.magic == ESPNOW_PACKET_MAGIC);
  assert(packet.version == ESPNOW_PACKET_VERSION);
  assert(packet.type == ESPNOW_PKT_P1);
  assert(packet.role == ESPNOW_ROLE_METER);
  assert(packet.seq == 42);

  espnow_packet_t decoded_packet;
  assert(espnow_packet_decode(&packet, sizeof(packet), &decoded_packet));

  p1_reading_t out;
  assert(espnow_packet_decode_p1(&decoded_packet, &out));
  assert(out.valid);
  assert(fabs(out.power_w - in.power_w) < 0.01);
  assert(fabs(out.energy_import_kwh - in.energy_import_kwh) < 0.01);
  assert(fabs(out.energy_export_kwh - in.energy_export_kwh) < 0.01);
  assert(fabs(out.gas_m3 - in.gas_m3) < 0.01);
  assert(fabs(out.voltage_v - in.voltage_v) < 0.1);
  assert(fabs(out.voltage_l2_v - in.voltage_l2_v) < 0.1);
  assert(fabs(out.voltage_l3_v - in.voltage_l3_v) < 0.1);
  assert(fabs(out.current_a - in.current_a) < 0.02);
  assert(fabs(out.current_l2_a - in.current_l2_a) < 0.02);
  assert(fabs(out.current_l3_a - in.current_l3_a) < 0.02);
}

static void test_corruption_and_length(void) {
  p1_reading_t in = {0};
  in.valid = true;
  in.power_w = 1.0;

  espnow_packet_t packet;
  espnow_packet_init_p1(&packet, ESPNOW_ROLE_METER, 1, &in, 0);

  espnow_packet_t out;

  uint8_t raw[sizeof(packet)];
  memcpy(raw, &packet, sizeof(packet));
  raw[0] ^= 0xFF;
  assert(!espnow_packet_decode(raw, sizeof(raw), &out));

  assert(!espnow_packet_decode(&packet, sizeof(packet) - 1, &out));
  assert(!espnow_packet_decode(&packet, sizeof(packet) + 1, &out));
}

static void test_pairing_packets(void) {
  uint8_t meter[6] = {1, 2, 3, 4, 5, 6};
  uint8_t inverter[6] = {6, 5, 4, 3, 2, 1};
  uint8_t key[16];
  for (int i = 0; i < 16; i++) {
    key[i] = (uint8_t)i;
  }

  espnow_packet_t packet;
  espnow_packet_t out;

  espnow_packet_init_pair_announce(&packet, ESPNOW_ROLE_INVERTER, inverter,
                                   0x12345678, true);
  assert(espnow_packet_decode(&packet, sizeof(packet), &out));
  assert(out.type == ESPNOW_PKT_PAIR_ANNOUNCE);
  assert(out.role == ESPNOW_ROLE_INVERTER);
  assert((out.flags & 0x02) != 0);
  assert(memcmp(out.u.pair.mac, inverter, 6) == 0);
  assert(out.u.pair.nonce == 0x12345678);

  espnow_packet_init_pair_response(&packet, ESPNOW_ROLE_METER, meter, inverter,
                                   0x12345678, key);
  assert(espnow_packet_decode(&packet, sizeof(packet), &out));
  assert(out.type == ESPNOW_PKT_PAIR_RESPONSE);
  assert(out.role == ESPNOW_ROLE_METER);
  assert(memcmp(out.u.pair.mac, meter, 6) == 0);
  assert(memcmp(out.u.pair.target_mac, inverter, 6) == 0);
  assert(memcmp(out.u.pair.key, key, 16) == 0);

  espnow_packet_init_pair_confirm(&packet, ESPNOW_ROLE_INVERTER, inverter, meter,
                                  0x12345678);
  assert(espnow_packet_decode(&packet, sizeof(packet), &out));
  assert(out.type == ESPNOW_PKT_PAIR_CONFIRM);
  assert(memcmp(out.u.pair.target_mac, meter, 6) == 0);
}

static void test_roles(void) {
  assert(strcmp(espnow_role_name(ESPNOW_ROLE_METER), "meter") == 0);
  assert(strcmp(espnow_role_name(ESPNOW_ROLE_INVERTER), "inverter") == 0);
  assert(strcmp(espnow_role_name(ESPNOW_ROLE_NONE), "none") == 0);
  assert(espnow_role_from_string("meter") == ESPNOW_ROLE_METER);
  assert(espnow_role_from_string("inverter") == ESPNOW_ROLE_INVERTER);
  assert(espnow_role_from_string("standalone") == ESPNOW_ROLE_NONE);
  assert(espnow_role_from_string(NULL) == ESPNOW_ROLE_NONE);
}

int main(void) {
  test_p1_roundtrip();
  test_corruption_and_length();
  test_pairing_packets();
  test_roles();
  printf("espnow packet tests passed (%zu-byte packet)\n",
         sizeof(espnow_packet_t));
  return 0;
}
