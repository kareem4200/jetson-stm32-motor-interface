#include <stdbool.h>

#include "stm32f401xc.h"
#include "clock.h"

static const uint32_t AHB_PRESCALER_TABLE[16] = {
    1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U,
    2U, 4U, 8U, 16U, 64U, 128U, 256U, 512U
};

static const uint32_t APB_PRESCALER_TABLE[8] = {
    1U, 1U, 1U, 1U, 2U, 4U, 8U, 16U
};

static const uint32_t PLLP_PRESCALER_TABLE[4] = {
    2U, 4U, 6U, 8U
};

static clock_status_t clock_hsi_init() {
    uint32_t timeout = CLOCK_STARTUP_POLL_LIMIT;
    // enable the HSI clock and wait for the RDY flag
    RCC->CR |= RCC_CR_HSION;
    while (((RCC->CR & RCC_CR_HSIRDY) >> RCC_CR_HSIRDY_Pos) == 0U) {
        if (timeout == 0U) {
            return CLOCK_ERROR_TIMEOUT;
        }
        timeout--;
    }
    return CLOCK_OK;
}

static clock_status_t clock_hse_init() {
    uint32_t timeout = CLOCK_STARTUP_POLL_LIMIT;
    // enable the HSE clock and wait for the RDY flag
    RCC->CR |= RCC_CR_HSEON;
    while (((RCC->CR & RCC_CR_HSERDY) >> RCC_CR_HSERDY_Pos) == 0U) {
        if (timeout == 0U) {
            return CLOCK_ERROR_TIMEOUT;
        }
        timeout--;
    }
    return CLOCK_OK;
}

clock_status_t clock_init(clock_src_t clk_src, clock_src_t pll_src) {
    if(clk_src != PLL_CLOCK && 
        clk_src != HSI_CLOCK &&
        clk_src != HSE_CLOCK) {
        return CLOCK_ERROR_INVALID_CLK_SRC;
    }

    if(clk_src == PLL_CLOCK && 
        pll_src != HSI_CLOCK &&
        pll_src != HSE_CLOCK) {
        return CLOCK_ERROR_INVALID_PLL_SRC;
    }

    uint32_t timeout = CLOCK_STARTUP_POLL_LIMIT;
    clock_status_t status;

    switch(clk_src) {
        case HSI_CLOCK:
            status = clock_hsi_init();

            if(status == CLOCK_ERROR_TIMEOUT) {
                return CLOCK_ERROR_TIMEOUT;
            }

            // select HSI as system clock (SW = 00) and wait for it to be used
            timeout = CLOCK_STARTUP_POLL_LIMIT;
            RCC->CFGR &= ~RCC_CFGR_SW;
            while ((RCC->CFGR & RCC_CFGR_SWS) != 0U) {
                if (timeout == 0U) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                timeout--;
            }
            // configure the prescalers to no division
            RCC->CFGR &= ~RCC_CFGR_HPRE;
            RCC->CFGR &= ~RCC_CFGR_PPRE2;
            RCC->CFGR &= ~RCC_CFGR_PPRE1;

            break;
    
        case HSE_CLOCK:
            status = clock_hse_init();

            if(status == CLOCK_ERROR_TIMEOUT) {
                return CLOCK_ERROR_TIMEOUT;
            }

            timeout = CLOCK_STARTUP_POLL_LIMIT;
            RCC->CFGR = ((RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSE);
            while (((RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos) != 1U) {
                if (timeout == 0U) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                timeout--;
            }

            // configure the prescalers to no division
            RCC->CFGR &= ~RCC_CFGR_HPRE;
            RCC->CFGR &= ~RCC_CFGR_PPRE2;
            RCC->CFGR &= ~RCC_CFGR_PPRE1;

            break;
            
        case PLL_CLOCK:
            if(((RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos) != 2U) {
                RCC->CR &= ~RCC_CR_PLLON;  // make sure PLL is disabled
            } else {
                // PLL is used as sysclk
                return CLOCK_ERROR;
            }

            timeout = CLOCK_STARTUP_POLL_LIMIT;
            while (((RCC->CR & RCC_CR_PLLRDY) >> RCC_CR_PLLRDY_Pos) != 0U) {
                if (timeout == 0U) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                timeout--;
            }

            // init pll src clk
            uint8_t m_val;
            if(pll_src == HSI_CLOCK) {
                status = clock_hsi_init();
                if(status == CLOCK_ERROR_TIMEOUT) {
                    return CLOCK_ERROR_TIMEOUT; 
                }
                m_val = 16U;
                RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLSRC;    // selct HSI as PLLSRC
            }
            else if(pll_src == HSE_CLOCK) {
                status = clock_hse_init();
                if(status == CLOCK_ERROR_TIMEOUT) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                m_val = 25U;
                RCC->PLLCFGR |= RCC_PLLCFGR_PLLSRC;    // selct HSE as PLLSRC
            }

            // to read from flash memory the LATENCY need to be written to
            // flash register depending on operating voltage
            // and CPU (HCLK) frequency (set to maximum 84 MHz) 
            // see table 6 and table 20 in reference manual
            FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY_Msk) | FLASH_ACR_LATENCY_2WS;
            // the mask covers only 3 bits and the actual bits are 4 in the register
            // discrepancy between ST header and ref manual but works for me I only need 2 bits
            timeout = CLOCK_STARTUP_POLL_LIMIT;
            while((FLASH->ACR & FLASH_ACR_LATENCY_Msk) != 2U) {
                if(timeout == 0U) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                timeout--;
            }

            // set M = 16 or 25, N = 336, P = 4, Q = 7 factors for PLL
            // input is given to PLL and divided by M to give VCO clock input
            // then multiplied by N to get VCO clock output
            // system clock is then (VCO clock output/P)
            // USB clock is (VCO clock output/Q)
            RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLM) | (m_val << RCC_PLLCFGR_PLLM_Pos);
            RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLN) | (336U << RCC_PLLCFGR_PLLN_Pos);
            RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLP) | (1U << RCC_PLLCFGR_PLLP_Pos);
            RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLQ) | (7U << RCC_PLLCFGR_PLLQ_Pos);

            // configure AHB and APB2 prescalers as no division and APB1 divide by 2
            RCC->CFGR &= ~RCC_CFGR_HPRE;
            RCC->CFGR &= ~RCC_CFGR_PPRE2;
            RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_PPRE1) | (4U << RCC_CFGR_PPRE1_Pos);

            RCC->CR |= RCC_CR_PLLON;
            timeout = CLOCK_STARTUP_POLL_LIMIT;
            while (((RCC->CR & RCC_CR_PLLRDY) >> RCC_CR_PLLRDY_Pos) != 1U) {
                if (timeout == 0U) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                timeout--;
            }
            RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | (2U << RCC_CFGR_SW_Pos);
            timeout = CLOCK_STARTUP_POLL_LIMIT;
            while (((RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos) != 2U) {
                if (timeout == 0U) {
                    return CLOCK_ERROR_TIMEOUT;
                }
                timeout--;
            }
    }

    return CLOCK_OK;
}

uint32_t clock_get_hclk_hz(void) {
    bool hsi = ((RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos) == 0U;
    bool hse = ((RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos) == 1U;
    bool pll = ((RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos) == 2U;
    uint8_t hpre_idx = (RCC->CFGR & RCC_CFGR_HPRE) >> RCC_CFGR_HPRE_Pos;
    uint32_t hpre = AHB_PRESCALER_TABLE[hpre_idx];

    if(hsi) {
        return 16000000U / hpre;
    } else if(hse) {
        return 25000000U / hpre;
    } else if(pll) {
        bool pll_src = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLSRC_Msk) >> RCC_PLLCFGR_PLLSRC_Pos);
        uint8_t m = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLM_Msk) >> RCC_PLLCFGR_PLLM_Pos);
        uint16_t n = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLN_Msk) >> RCC_PLLCFGR_PLLN_Pos);
        uint8_t p_idx = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLP) >> RCC_PLLCFGR_PLLP_Pos);
        uint8_t p = PLLP_PRESCALER_TABLE[p_idx];

        if(pll_src == true) {
            // HSE source
            uint32_t sysclk = ((25000000U / m) * n) / p;
            return sysclk / hpre;
        } else if(pll_src == false) {
            // HSI source
            uint32_t sysclk = ((16000000U / m) * n) / p;
            return sysclk / hpre;
        }
    }

    return 0U;
}

uint32_t clock_get_pclk_hz(clock_bus_t bus) {
    uint32_t ppre_idx = 0U;
    if (bus == CLOCK_BUS_APB1) {
        ppre_idx = (RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos;
    } else if (bus == CLOCK_BUS_APB2) {
        ppre_idx = (RCC->CFGR & RCC_CFGR_PPRE2) >> RCC_CFGR_PPRE2_Pos;
    } else {
        return 0U;
    }

    uint32_t hclk_hz = clock_get_hclk_hz();

    return hclk_hz / APB_PRESCALER_TABLE[ppre_idx];
}

uint32_t clock_get_timerclk_hz(clock_bus_t bus) {
    uint32_t ppre_idx = 0U;
    if (bus == CLOCK_BUS_APB1) {
        ppre_idx = (RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos;
    } else if (bus == CLOCK_BUS_APB2) {
        ppre_idx = (RCC->CFGR & RCC_CFGR_PPRE2) >> RCC_CFGR_PPRE2_Pos;
    } else {
        return 0U;
    }

    uint32_t pclk_hz = clock_get_pclk_hz(bus);

    if (APB_PRESCALER_TABLE[ppre_idx] > 1U) {
        return pclk_hz * 2U;
    } else {
        return pclk_hz;
    }
}