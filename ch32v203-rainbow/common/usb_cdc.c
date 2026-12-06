/*
 * Minimal USB CDC-ACM glue on top of ch32fun's fsusb stack.
 *
 * - enumerates as a plain CDC serial port
 * - accumulates received bytes into newline-terminated commands
 * - sends replies on CDC data IN endpoint 3
 */

#include "ch32fun.h"
#include "fsusb.h"
#include "usb_cdc.h"
#include <string.h>

#define USB_RX_RING  1024
#define USB_LINE_MAX 600

static volatile uint8_t  rx_ring[USB_RX_RING];
static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;

static char        line_buf[USB_LINE_MAX];
static uint16_t    line_len;
static usb_line_cb_t line_cb;

/* 115200 8N1, only used to satisfy the host's CDC requests. */
static const uint8_t cdc_line_coding[7] = {
    0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08
};

void usb_cdc_init(void)
{
    USBFSSetup();
}

void usb_cdc_set_line_handler(usb_line_cb_t cb)
{
    line_cb = cb;
}

int usb_cdc_write(const void *data, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t off = 0;

    while (off < len) {
        uint32_t chunk = len - off;
        if (chunk > USBFS_PACKET_SIZE) {
            chunk = USBFS_PACKET_SIZE;
        }

        int ok = 0;
        for (int tries = 0; tries < 1000; tries++) {
            int r = USBFS_SendEndpointNEW(3, (uint8_t *)(p + off), (int)chunk, 1);
            if (r == 0) {
                ok = 1;
                break;
            }
            Delay_Ms(1);
        }
        if (!ok) {
            return -1;
        }
        off += chunk;
    }

    return (int)len;
}

/* Best-effort write: never blocks waiting for a host to read. */
int usb_cdc_write_try(const void *data, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t off = 0;

    while (off < len) {
        uint32_t chunk = len - off;
        if (chunk > USBFS_PACKET_SIZE) {
            chunk = USBFS_PACKET_SIZE;
        }

        int r = USBFS_SendEndpointNEW(3, (uint8_t *)(p + off), (int)chunk, 1);
        if (r != 0) {
            return -1;
        }
        off += chunk;
    }

    return (int)len;
}

void usb_cdc_poll(void)
{
    while (rx_tail != rx_head) {
        char c = (char)rx_ring[rx_tail];
        rx_tail = (uint16_t)((rx_tail + 1) % USB_RX_RING);

        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            if (line_len) {
                line_buf[line_len] = 0;
                if (line_cb) {
                    line_cb(line_buf);
                }
                line_len = 0;
            }
        } else if (line_len < USB_LINE_MAX - 1) {
            line_buf[line_len++] = c;
        }
    }
}

/* ---- fsusb callbacks -------------------------------------------------- */

int HandleInRequest(struct _USBState *ctx, int endp, uint8_t *data, int len)
{
    (void)ctx;
    (void)endp;
    (void)data;
    (void)len;
    return 0;
}

void HandleDataOut(struct _USBState *ctx, int endp, uint8_t *data, int len)
{
    if (endp == 0) {
        ctx->USBFS_SetupReqLen = 0;
        return;
    }

    if (endp != 2) {
        return;
    }

    for (int i = 0; i < len; i++) {
        uint16_t next = (uint16_t)((rx_head + 1) % USB_RX_RING);
        if (next != rx_tail) {
            rx_ring[rx_head] = data[i];
            rx_head = next;
        }
    }
}

int HandleSetupCustom(struct _USBState *ctx, int setup_code)
{
    if (ctx->USBFS_SetupReqType & USB_REQ_TYP_CLASS) {
        switch (setup_code) {
        case CDC_SET_LINE_CODING:
        case CDC_SET_LINE_CTLSTE:
        case CDC_SEND_BREAK:
            return ctx->USBFS_SetupReqLen ? ctx->USBFS_SetupReqLen : -1;

        case CDC_GET_LINE_CODING:
            ctx->pCtrlPayloadPtr = (uint8_t *)cdc_line_coding;
            return (int)sizeof(cdc_line_coding);

        default:
            return 0;
        }
    }

    return -1;
}
