#ifndef DRIVERS_CLOCK_H_
#define DRIVERS_CLOCK_H_

#include "stm32f401xc.h"
#include <stdint.h>
#include <stdbool.h>

#define CLOCK_STARTUP_POLL_LIMIT 1000000U

typedef enum {
    HSI_CLOCK,
    HSE_CLOCK,
    PLL_CLOCK
} clock_src_t;

typedef enum {
    CLOCK_BUS_APB1,
    CLOCK_BUS_APB2
} clock_bus_t;

typedef enum {
    CLOCK_OK,
    CLOCK_ERROR,
    CLOCK_ERROR_TIMEOUT,
    CLOCK_ERROR_INVALID_CLK_SRC,
    CLOCK_ERROR_INVALID_PLL_SRC,
} clock_status_t;

struct clock_config {
    clock_src_t current_clock_src;
    uint32_t sysclk_hz;
    uint32_t hclk_hz;
    uint32_t pclk1_hz;
    uint32_t pclk2_hz;
};

clock_status_t clock_init(clock_src_t clk_src, clock_src_t pll_src);
uint32_t clock_get_hclk_hz(void);
uint32_t clock_get_pclk_hz(clock_bus_t bus);
uint32_t clock_get_timerclk_hz(clock_bus_t bus);

#endif // DRIVERS_CLOCK_H_