
#ifndef USB_CDC_H
#define USB_CDC_H

#include <stdint.h>

typedef void (*usb_line_cb_t)(const char *line);

/* Initialize USB CDC */
void usb_cdc_init(void);

/* Register newline-delimited command handler */
void usb_cdc_set_line_handler(usb_line_cb_t cb);

/* Send data to USB host */
int usb_cdc_write(const void *data, uint32_t len);

/* Non-blocking send attempt */
int usb_cdc_write_try(const void *data, uint32_t len);

/* Process received data */
void usb_cdc_poll(void);

#endif
