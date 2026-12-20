#ifndef USB_H
#define USB_H

#include "tusb.h"

typedef enum {
    USB_OK,
    USB_ERROR_CLOCK,
    USB_ERROR_INIT
} usb_status_t;

usb_status_t usb_init(void);
void usb_reset(void);
void OTG_FS_IRQHandler();

#endif // USB_H