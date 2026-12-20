#ifndef USB_H_
#define USB_H_

#define HCLK    25000000U
#define USB_CLK 48000000U
#define RHPORT  0

typedef enum {
    USB_OK,
    USB_ERROR_CLOCK,
    USB_ERROR_INIT,
} usb_status_t;

usb_status_t usb_init(void);
void usb_reset(void);
void OTG_FS_IRQHandler(void);

#endif // USB_H_