#pragma once
#include <stdbool.h>
#include <stdint.h>

void usb_cdc_init(void);
void usb_cdc_poll(void);                 /* main loop: push queued output */
void usb_cdc_write(const void *p, unsigned n);
int  usb_cdc_getc(void);
bool usb_cdc_configured(void);
bool usb_cdc_dtr(void);                  /* a terminal has the port open */
bool usb_cdc_take_open_event(void);      /* DTR went high since last call */
