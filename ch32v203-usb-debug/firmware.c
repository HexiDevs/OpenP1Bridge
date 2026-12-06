
#include "ch32fun.h"
#include "usb_cdc.h"

#include <string.h>

static void handle_line(const char *line) {
  static const char prefix[] = "Received: ";
  static const char newline[] = "\r\n";

  usb_cdc_write(prefix, sizeof(prefix) - 1);
  usb_cdc_write(line, strlen(line));
  usb_cdc_write(newline, sizeof(newline) - 1);
}

int main(void) {
  /* Initialize MCU clocks and peripherals. */
  SystemInit();

  /* Register command handler. */
  usb_cdc_set_line_handler(handle_line);

  /* Initialize USB CDC. */
  usb_cdc_init();

  /* Enable global interrupts. */
  __enable_irq();

  /* Main application loop. */
  while (1) {

    usb_cdc_poll();
  }

  return 0;
}
