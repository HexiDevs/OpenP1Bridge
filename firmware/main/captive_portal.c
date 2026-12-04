#include "captive_portal.h"

#include <string.h>

#include "app_config.h"

#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"

// Small UDP server that hijacks DNS lookups made by captive-portal clients.
#define DNS_PORT 53
#define DNS_MAX_PACKET 512
#define DNS_TTL 60

// ARPA/DNS record types we answer with an A record for.
#define DNS_TYPE_A 1
#define DNS_TYPE_ANY 255

static const char *TAG = APP_LOG_TAG;

static volatile bool s_running = false;
static TaskHandle_t s_task = NULL;
static int s_sock = -1;
static uint32_t s_ap_ip = 0;

static uint16_t read_u16(const uint8_t *p) {
  return (uint16_t)((p[0] << 8) | p[1]);
}

static void write_u16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)(v & 0xff);
}

static void write_u32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)(v & 0xff);
}

// Length in bytes of the label-encoded QNAME at `p`, including the terminating
// zero. Returns 0 when the name is malformed or runs past `len`.
static size_t qname_len(const uint8_t *p, size_t len) {
  size_t i = 0;
  while (i < len) {
    uint8_t label = p[i];
    if (label == 0) {
      return i + 1;
    }
    if ((label & 0xc0) == 0xc0) {
      // Compression pointer: 2 bytes. Only valid as the final part of a name.
      return (i + 2 <= len) ? i + 2 : 0;
    }
    i += 1 + label;
  }
  return 0;
}

// Resolve the AP address from the default Wi-Fi AP netif, falling back to the
// ESP-IDF default soft-AP address.
static void resolve_ap_ip(void) {
  esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  esp_netif_ip_info_t info = {0};
  if (netif && esp_netif_get_ip_info(netif, &info) == ESP_OK &&
      info.ip.addr != 0) {
    s_ap_ip = info.ip.addr;
  } else {
    s_ap_ip = inet_addr("192.168.4.1");
  }
}

// Build a reply that points every A query at the AP and send it back.
static void handle_query(int sock, const uint8_t *pkt, size_t pkt_len,
                         const struct sockaddr_in *from) {
  if (pkt_len < 12) {
    return;
  }

  uint16_t flags = read_u16(pkt + 2);
  uint16_t qdcount = read_u16(pkt + 4);

  // Ignore anything that is not a single-question client query.
  if ((flags & 0x8000) != 0 || qdcount == 0) {
    return;
  }

  size_t name_len = qname_len(pkt + 12, pkt_len - 12);
  if (name_len == 0 || 12 + name_len + 4 > pkt_len) {
    return;
  }

  uint16_t qtype = read_u16(pkt + 12 + name_len);
  size_t question_end = 12 + name_len + 4;
  if (question_end > DNS_MAX_PACKET) {
    return;
  }

  uint8_t resp[DNS_MAX_PACKET];
  memcpy(resp, pkt, question_end);

  write_u16(resp + 0, read_u16(pkt + 0));   // same transaction id
  write_u16(resp + 2, 0x8400 | (flags & 0x0100));  // QR|AA, echo RD
  write_u16(resp + 4, 1);                   // one question
  write_u16(resp + 8, 0);                   // no authority records
  write_u16(resp + 10, 0);                  // no additional records

  bool answer = (qtype == DNS_TYPE_A || qtype == DNS_TYPE_ANY) &&
                s_ap_ip != 0;
  write_u16(resp + 6, answer ? 1 : 0);      // answer count

  size_t resp_len = question_end;
  if (answer) {
    resp[resp_len++] = 0xc0;  // pointer to the question name at offset 12
    resp[resp_len++] = 0x0c;
    write_u16(resp + resp_len, DNS_TYPE_A);
    resp_len += 2;
    write_u16(resp + resp_len, 1);  // IN class
    resp_len += 2;
    write_u32(resp + resp_len, DNS_TTL);
    resp_len += 4;
    write_u16(resp + resp_len, 4);  // RDLENGTH
    resp_len += 2;
    memcpy(resp + resp_len, &s_ap_ip, 4);  // network byte order
    resp_len += 4;
  }

  sendto(sock, resp, resp_len, 0, (const struct sockaddr *)from,
         sizeof(*from));
}

static void dns_task(void *arg) {
  (void)arg;

  int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0) {
    ESP_LOGE(TAG, "captive portal: socket() failed");
    s_running = false;
    s_task = NULL;
    vTaskDelete(NULL);
    return;
  }

  struct timeval timeout = {.tv_sec = 1, .tv_usec = 0};
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

  struct sockaddr_in addr = {0};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(DNS_PORT);
  if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    ESP_LOGE(TAG, "captive portal: bind(:%d) failed", DNS_PORT);
    close(sock);
    s_running = false;
    s_task = NULL;
    vTaskDelete(NULL);
    return;
  }

  s_sock = sock;
  ESP_LOGI(TAG, "Captive portal DNS listening on :%d", DNS_PORT);

  uint8_t buf[DNS_MAX_PACKET];
  while (s_running) {
    struct sockaddr_in from = {0};
    socklen_t from_len = sizeof(from);
    int len = recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *)&from,
                       &from_len);
    if (len > 0) {
      handle_query(sock, buf, (size_t)len, &from);
    }
  }

  close(sock);
  s_sock = -1;
  s_task = NULL;
  vTaskDelete(NULL);
}

void captive_portal_start(void) {
  resolve_ap_ip();
  if (s_running) {
    return;
  }

  s_running = true;
  if (xTaskCreate(dns_task, "captive_dns", 4096, NULL, 5, &s_task) != pdPASS) {
    ESP_LOGE(TAG, "captive portal: failed to start DNS task");
    s_running = false;
    s_task = NULL;
  }
}

void captive_portal_stop(void) {
  s_running = false;
}

bool captive_portal_active(void) { return s_running; }

uint32_t captive_portal_ip(void) { return s_ap_ip; }
