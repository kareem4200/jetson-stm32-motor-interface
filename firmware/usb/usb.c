#include <clock.h>
#include <gpio.h>
#include <usb.h>


static const gpio_config_t usb_pins_config = {
    .mode = GPIO_MODE_ALTERNATE,
    .otype = GPIO_OTYPE_PUSH_PULL,
    .pupd = GPIO_PUPD_NONE,
    .ospeed = GPIO_OSPEED_VERY_HIGH,
    .af = 10
};

static const tusb_rhport_init_t dev_init = {
    .role = TUSB_ROLE_DEVICE,
    .speed = TUSB_SPEED_FULL
};

static usb_status_t usb_configure_pins() {
    gpio_status_t status_11 = gpio_init(GPIOA, 11, &usb_pins_config);
    gpio_status_t status_12 = gpio_init(GPIOA, 12, &usb_pins_config);

    if((status_11 != GPIO_STATUS_OK) || (status_12 != GPIO_STATUS_OK)) {
        return USB_ERROR_INIT;
    }

    return USB_OK;
}

// makes sure:
// 1. PLL is clock source
// 2. HSE is the PLL source
// 3. The USB peripheral clock is 48 MHz
static usb_status_t usb_verify_clock() {
    bool pll = ((RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos) == 2U;
    bool pll_src = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLSRC_Msk) >> RCC_PLLCFGR_PLLSRC_Pos);

    if(!(pll & pll_src)) {
        return USB_ERROR_CLOCK;
    }

    uint64_t m = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLM_Msk) >> RCC_PLLCFGR_PLLM_Pos);
    uint64_t n = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLN_Msk) >> RCC_PLLCFGR_PLLN_Pos);
    uint64_t q = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLQ_Msk) >> RCC_PLLCFGR_PLLQ_Pos);

    uint32_t usb_clock = (25000000U * n) / (m * q);

    if(usb_clock != 48000000U) {
        return USB_ERROR_CLOCK;
    }

    return USB_OK;
}

static void usb_enable_peripheral_clock() {

    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;

}

// deactivate VBUS sensing and SOF
// static void usb_configure_vbus_sof() {
//     // disable VBUS sensing and SOF
//     USB_OTG_FS->GCCFG = USB_OTG_FS->GCCFG & ~USB_OTG_GCCFG_VBUSASEN;
//     USB_OTG_FS->GCCFG = USB_OTG_FS->GCCFG & ~USB_OTG_GCCFG_SOFOUTEN;
// }

usb_status_t usb_init() {

    usb_status_t status;

    status = usb_verify_clock();

    if(status != USB_OK) {
        return USB_ERROR_CLOCK;
    }

    usb_enable_peripheral_clock();

    status = usb_configure_pins();

    if(status != USB_OK) {
        return USB_ERROR_INIT;
    }

    tusb_init(0, &dev_init);

    NVIC_SetPriority(OTG_FS_IRQn, 5U);
    NVIC_EnableIRQ(OTG_FS_IRQn);

    return USB_OK;
}

void usb_reset();

void OTG_FS_IRQHandler() {

    tusb_int_handler(0, true);

}