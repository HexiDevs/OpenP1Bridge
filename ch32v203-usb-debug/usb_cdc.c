
#include "usb_cdc.h"
#include "ch32fun.h"
#include "fsusb.h"

#include <string.h>

/* Buffer configuration */

#define USB_RX_RING 1024
#define USB_LINE_MAX 600
#define USB_RX_MASK (USB_RX_RING - 1)

#if (USB_RX_RING & (USB_RX_RING - 1)) != 0
#error USB_RX_RING must be a power of two
#endif

static volatile uint8_t rx_ring[USB_RX_RING];

static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;

static char line_buf[USB_LINE_MAX];
static uint16_t line_len;

static usb_line_cb_t line_cb;

/* Default CDC line coding: 115200, 8N1 */

static uint8_t cdc_line_coding[7] = {0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08};

/* --------------------------------------------------------------------------
 * Initialization
 * -------------------------------------------------------------------------- */

void usb_cdc_init(void) {
  rx_head = 0;
  rx_tail = 0;
  line_len = 0;

  USBFSSetup();
}

void usb_cdc_set_line_handler(usb_line_cb_t cb) { line_cb = cb; }

/* --------------------------------------------------------------------------
 * USB transmission
 * -------------------------------------------------------------------------- */

int usb_cdc_write(const void *data, uint32_t len) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t offset = 0;

  while (offset < len) {

    uint32_t chunk = len - offset;

    if (chunk > USBFS_PACKET_SIZE) {
      chunk = USBFS_PACKET_SIZE;
    }

    int sent = 0;

    for (int tries = 0; tries < 1000; tries++) {

      int result =
          USBFS_SendEndpointNEW(3, (uint8_t *)(p + offset), (int)chunk, 1);

      if (result == 0) {
        sent = 1;
        break;
      }

      Delay_Ms(1);
    }

    if (!sent) {
      return -1;
    }

    offset += chunk;
  }

  return (int)len;
}

int usb_cdc_write_try(const void *data, uint32_t len) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t offset = 0;

  while (offset < len) {

    uint32_t chunk = len - offset;

    if (chunk > USBFS_PACKET_SIZE) {
      chunk = USBFS_PACKET_SIZE;
    }

    int result =
        USBFS_SendEndpointNEW(3, (uint8_t *)(p + offset), (int)chunk, 1);

    if (result != 0) {
      return -1;
    }

    offset += chunk;
  }

  return (int)len;
}

/* --------------------------------------------------------------------------
 * Receive processing
 * -------------------------------------------------------------------------- */

void usb_cdc_poll(void) {
  while (rx_tail != rx_head) {

    char c = (char)rx_ring[rx_tail];

    rx_tail = (rx_tail + 1) & USB_RX_MASK;

    if (c == '\r') {
      continue;
    }

    if (c == '\n') {

      if (line_len > 0) {

        line_buf[line_len] = '\0';

        if (line_cb) {
          line_cb(line_buf);
        }

        line_len = 0;
      }

    } else {

      if (line_len < USB_LINE_MAX - 1) {
        line_buf[line_len++] = c;
      }
    }
  }
}

/* --------------------------------------------------------------------------
 * fsusb callbacks
 * -------------------------------------------------------------------------- */

int HandleInRequest(struct _USBState *ctx, int endp, uint8_t *data, int len) {
  (void)ctx;
  (void)endp;
  (void)data;
  (void)len;

  /* No CDC notification data currently needed. */
  return 0;
}

void HandleDataOut(struct _USBState *ctx, int endp, uint8_t *data, int len) {
  /* EP0: Control transfer data */
  if (endp == 0) {

    if (ctx->USBFS_SetupReqCode == CDC_SET_LINE_CODING &&
        len == sizeof(cdc_line_coding)) {

      memcpy(cdc_line_coding, data, sizeof(cdc_line_coding));
    }

    /* Complete the control transfer. */
    ctx->USBFS_SetupReqLen = 0;
    return;
  }

  /* EP2: CDC data OUT */
  if (endp != 2) {
    return;
  }

  for (int i = 0; i < len; i++) {

    uint16_t next = (rx_head + 1) & USB_RX_MASK;

    /* Drop incoming byte if the buffer is full. */
    if (next == rx_tail) {
      break;
    }

    rx_ring[rx_head] = data[i];
    rx_head = next;
  }
}

/* --------------------------------------------------------------------------
 * CDC class-specific requests
 * -------------------------------------------------------------------------- */

int HandleSetupCustom(struct _USBState *ctx, int setup_code) {
  if (!(ctx->USBFS_SetupReqType & USB_REQ_TYP_CLASS)) {
    return 0;
  }

  switch (setup_code) {

  case CDC_SET_LINE_CODING:

    /* Host sends seven bytes through EP0 OUT. */
    if (ctx->USBFS_SetupReqLen == sizeof(cdc_line_coding)) {
      return sizeof(cdc_line_coding);
    }

    return 0;

  case CDC_GET_LINE_CODING:

    /* Host requests current line coding. */
    ctx->pCtrlPayloadPtr = cdc_line_coding;

    if (ctx->USBFS_SetupReqLen < sizeof(cdc_line_coding)) {
      return ctx->USBFS_SetupReqLen;
    }

    return sizeof(cdc_line_coding);

  case CDC_SET_LINE_CTLSTE:

  case CDC_SEND_BREAK:

    /*
     * These requests have no data stage.
     * fsusb uses -1 to complete the zero-length status stage.
     */
    return -1;

  default:
    return 0;
  }
}
