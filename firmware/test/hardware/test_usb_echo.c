#include "clock.h"
#include "tusb.h"
#include "usb.h"

int main(void) {

    clock_status_t clk_status = clock_init(PLL_CLOCK, HSE_CLOCK);
    usb_status_t usb_status = usb_init();

    if ((clk_status != CLOCK_OK) || (usb_status != USB_OK)) {
        return -1;
    }

    while (1) {
        tud_task();

        uint8_t buf[64];

        if (tud_cdc_n_available(0)) {
            uint32_t cnt = tud_cdc_n_read(0, buf, sizeof(buf));

            for (uint16_t idx = 0; idx < cnt; idx++) {
                tud_cdc_n_write_char(0, buf[idx]);
            }
            tud_cdc_n_write_flush(0);
        }
    }
}
