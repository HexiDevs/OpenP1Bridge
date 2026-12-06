#ifndef _USB_CONFIG_H
#define _USB_CONFIG_H

#include "funconfig.h"
#include "ch32fun.h"

#ifndef USB_VID
#define USB_VID 0x1209
#endif
#ifndef USB_PID
#define USB_PID 0x2030
#endif
#ifndef USB_PRODUCT
#define USB_PRODUCT u"CH32V203"
#endif
#ifndef USB_MANUFACTURER
#define USB_MANUFACTURER u"ch32v203-rainbow"
#endif

#define FUSB_BUFFERS_NUMBER   4
#define FUSB_EP1_MODE         USBFS_EP_MODE_TX   /* CDC interrupt IN */
#define FUSB_EP2_MODE         USBFS_EP_MODE_RX   /* CDC data OUT */
#define FUSB_EP3_MODE         USBFS_EP_MODE_TX   /* CDC data IN */
#define FUSB_SUPPORTS_SLEEP   0
#define FUSB_HID_INTERFACES   0
#define FUSB_CURSED_TURBO_DMA 0
#define FUSB_HID_USER_REPORTS 0
#define FUSB_IO_PROFILE       0
#define FUSB_USE_HPE          FUNCONF_ENABLE_HPE
#define FUSB_USER_HANDLERS    1
#define FUSB_USE_DMA7_COPY    0
#define FUSB_VDD_5V           FUNCONF_USE_5V_VDD

#include "usb_defines.h"

#define FUSB_USB_VID  USB_VID
#define FUSB_USB_PID  USB_PID
#define FUSB_USB_REV  0x0100
#define FUSB_STR_MANUFACTURER USB_MANUFACTURER
#define FUSB_STR_PRODUCT      USB_PRODUCT
#define FUSB_STR_SERIAL       u"0001"

static const uint8_t device_descriptor[] = {
    18,        /* bLength */
    1,         /* bDescriptorType (Device) */
    0x10, 0x01,/* bcdUSB 1.1 */
    0x02,      /* bDeviceClass (CDC) */
    0x00,      /* bDeviceSubClass */
    0x00,      /* bDeviceProtocol */
    64,        /* bMaxPacketSize0 */
    (uint8_t)(FUSB_USB_VID), (uint8_t)(FUSB_USB_VID >> 8),
    (uint8_t)(FUSB_USB_PID), (uint8_t)(FUSB_USB_PID >> 8),
    (uint8_t)(FUSB_USB_REV), (uint8_t)(FUSB_USB_REV >> 8),
    1,         /* iManufacturer */
    2,         /* iProduct */
    3,         /* iSerialNumber */
    1          /* bNumConfigurations */
};

static const uint8_t config_descriptor[] = {
    /* Configuration */
    0x09, 0x02, 0x43, 0x00, 0x02, 0x01, 0x00, 0x80, 0x32,

    /* Communication interface */
    0x09, 0x04, 0x00, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,

    /* CDC header */
    0x05, 0x24, 0x00, 0x10, 0x01,
    /* CDC call management */
    0x05, 0x24, 0x01, 0x00, 0x01,
    /* CDC abstract control management */
    0x04, 0x24, 0x02, 0x02,
    /* CDC union */
    0x05, 0x24, 0x06, 0x00, 0x01,

    /* CDC interrupt IN endpoint 1 */
    0x07, 0x05, 0x81, 0x03, 0x40, 0x00, 0x01,

    /* Data interface */
    0x09, 0x04, 0x01, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,

    /* Bulk OUT endpoint 2 */
    0x07, 0x05, 0x02, 0x02, 0x40, 0x00, 0x00,
    /* Bulk IN endpoint 3 */
    0x07, 0x05, 0x83, 0x02, 0x40, 0x00, 0x00
};

struct usb_string_descriptor_struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t wString[];
};

static const struct usb_string_descriptor_struct language __attribute__((section(".rodata"))) = {
    4, 3, { 0x0409 }
};
static const struct usb_string_descriptor_struct string1 __attribute__((section(".rodata"))) = {
    sizeof(FUSB_STR_MANUFACTURER), 3, FUSB_STR_MANUFACTURER
};
static const struct usb_string_descriptor_struct string2 __attribute__((section(".rodata"))) = {
    sizeof(FUSB_STR_PRODUCT), 3, FUSB_STR_PRODUCT
};
static const struct usb_string_descriptor_struct string3 __attribute__((section(".rodata"))) = {
    sizeof(FUSB_STR_SERIAL), 3, FUSB_STR_SERIAL
};

static const struct descriptor_list_struct {
    uint32_t      lIndexValue;
    const uint8_t *addr;
    uint8_t       length;
} descriptor_list[] = {
    {0x00000100, device_descriptor, sizeof(device_descriptor)},
    {0x00000200, config_descriptor, sizeof(config_descriptor)},
    {0x00000300, (const uint8_t *)&language, 4},
    {0x04090301, (const uint8_t *)&string1, string1.bLength},
    {0x04090302, (const uint8_t *)&string2, string2.bLength},
    {0x04090303, (const uint8_t *)&string3, string3.bLength}
};

#define DESCRIPTOR_LIST_ENTRIES (sizeof(descriptor_list) / sizeof(descriptor_list[0]))

#endif
