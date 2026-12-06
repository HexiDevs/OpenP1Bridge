
#ifndef _USB_CONFIG_H
#define _USB_CONFIG_H

#include "ch32fun.h"
#include "funconfig.h"

/* USB endpoint configuration */

#define FUSB_BUFFERS_NUMBER 4

#define FUSB_EP1_MODE USBFS_EP_MODE_TX
#define FUSB_EP2_MODE USBFS_EP_MODE_RX
#define FUSB_EP3_MODE USBFS_EP_MODE_TX

#define FUSB_SUPPORTS_SLEEP 0
#define FUSB_HID_INTERFACES 0
#define FUSB_CURSED_TURBO_DMA 0
#define FUSB_HID_USER_REPORTS 0
#define FUSB_IO_PROFILE 0

#define FUSB_USE_HPE FUNCONF_ENABLE_HPE
#define FUSB_USER_HANDLERS 1
#define FUSB_USE_DMA7_COPY 0
#define FUSB_VDD_5V FUNCONF_USE_5V_VDD

#include "usb_defines.h"

/* USB identity */

#define FUSB_USB_VID 0x1209
#define FUSB_USB_PID 0x2030
#define FUSB_USB_REV 0x0100

#define FUSB_STR_MANUFACTURER u"ch32v203-rainbow"
#define FUSB_STR_PRODUCT u"CH32V203"
#define FUSB_STR_SERIAL u"0001"

/* Device descriptor */

static const uint8_t device_descriptor[] = {18,
                                            0x01,
                                            0x10,
                                            0x01,

                                            0x02,
                                            0x00,
                                            0x00,

                                            64,

                                            (uint8_t)(FUSB_USB_VID),
                                            (uint8_t)(FUSB_USB_VID >> 8),

                                            (uint8_t)(FUSB_USB_PID),
                                            (uint8_t)(FUSB_USB_PID >> 8),

                                            (uint8_t)(FUSB_USB_REV),
                                            (uint8_t)(FUSB_USB_REV >> 8),

                                            1,
                                            2,
                                            3,

                                            1};

/* CDC configuration descriptor */

static const uint8_t config_descriptor[] = {
    /* Configuration */
    0x09, 0x02, 0x43, 0x00, 0x02, 0x01, 0x00, 0x80, 0x32,

    /* Communication interface */
    0x09, 0x04, 0x00, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,

    /* CDC Header */
    0x05, 0x24, 0x00, 0x10, 0x01,

    /* CDC Call Management */
    0x05, 0x24, 0x01, 0x00, 0x01,

    /* CDC Abstract Control Management */
    0x04, 0x24, 0x02, 0x02,

    /* CDC Union */
    0x05, 0x24, 0x06, 0x00, 0x01,

    /* EP1: Interrupt IN */
    0x07, 0x05, 0x81, 0x03, 0x40, 0x00, 0x01,

    /* Data interface */
    0x09, 0x04, 0x01, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,

    /* EP2: Bulk OUT */
    0x07, 0x05, 0x02, 0x02, 0x40, 0x00, 0x00,

    /* EP3: Bulk IN */
    0x07, 0x05, 0x83, 0x02, 0x40, 0x00, 0x00};

/* String descriptors */

struct usb_string_descriptor_struct {
  uint8_t bLength;
  uint8_t bDescriptorType;
  uint16_t wString[];
};

static const struct usb_string_descriptor_struct language
    __attribute__((section(".rodata"))) = {4, 3, {0x0409}};

static const struct usb_string_descriptor_struct string1
    __attribute__((section(".rodata"))) = {sizeof(FUSB_STR_MANUFACTURER), 3,
                                           FUSB_STR_MANUFACTURER};

static const struct usb_string_descriptor_struct string2
    __attribute__((section(".rodata"))) = {sizeof(FUSB_STR_PRODUCT), 3,
                                           FUSB_STR_PRODUCT};

static const struct usb_string_descriptor_struct string3
    __attribute__((section(".rodata"))) = {sizeof(FUSB_STR_SERIAL), 3,
                                           FUSB_STR_SERIAL};

/* Descriptor lookup table */

static const struct descriptor_list_struct {
  uint32_t lIndexValue;
  const uint8_t *addr;
  uint8_t length;
} descriptor_list[] = {

    {0x00000100, device_descriptor, sizeof(device_descriptor)},
    {0x00000200, config_descriptor, sizeof(config_descriptor)},

    {0x00000300, (const uint8_t *)&language, 4},

    {0x04090301, (const uint8_t *)&string1, string1.bLength},
    {0x04090302, (const uint8_t *)&string2, string2.bLength},
    {0x04090303, (const uint8_t *)&string3, string3.bLength}};

#define DESCRIPTOR_LIST_ENTRIES                                                \
  (sizeof(descriptor_list) / sizeof(descriptor_list[0]))

#endif
