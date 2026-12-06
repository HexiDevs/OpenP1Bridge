#ifndef CH32V203_RAINBOW_USB_CDC_H
#define CH32V203_RAINBOW_USB_CDC_H

#include <stdint.h>

typedef void (*usb_line_cb_t)(const char *line);

void usb_cdc_init(void);
void usb_cdc_poll(void);
int  usb_cdc_write(const void *data, uint32_t len);
int  usb_cdc_write_try(const void *data, uint32_t len);
void usb_cdc_set_line_handler(usb_line_cb_t cb);

#endif
