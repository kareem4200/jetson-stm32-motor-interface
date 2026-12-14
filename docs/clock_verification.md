# STM32F401 Clock Verification

## Test information

| Field | Value |
|---|---|
| MCU | STM32F401RCT6 |
| Commit | c57b495 |
| HSI frequency | 16 MHz (nominal) |
| HSE frequency | 25 MHz (read from the onboard crystal) |
| PLL configuration | N = 336, P = 4, Q = 7 |
| PLLM | 16 (HSI) / 25 (HSE) The VCO_IN needs to be in range 1-2 MHz |

## 1. HSI as system clock

Configuration: `clock_init(HSI_CLOCK, HSI_CLOCK)`

AHB, APB1 and APB2 prescalers are all ÷1.

| Clock | Expected (MHz) | Observed (MHz) | Pass/Fail |
|---|---:|---:|---|
| HCLK | 16 | 16 | Pass |
| PCLK1 | 16 | 16 | Pass |
| PCLK2 | 16 | 16 | Pass |
| TIM APB1 | 16 | 16 | Pass |
| TIM APB2 | 16 | 16 | Pass |

## 2. HSE as system clock

Configuration: `clock_init(HSE_CLOCK, HSE_CLOCK)`

AHB, APB1 and APB2 prescalers are all ÷1.

| Clock | Expected (MHz) | Observed (MHz) | Pass/Fail |
|---|---:|---:|---|
| HCLK | 25 | 25 | Pass |
| PCLK1 | 25 | 25 | Pass |
| PCLK2 | 25 | 25 | Pass |
| TIM APB1 | 25 | 25 | Pass |
| TIM APB2 | 25 | 25 | Pass |

## 3. PLL with HSI source

Configuration: `clock_init(PLL_CLOCK, HSI_CLOCK)`

PLL: M = 16, N = 336, P = 4, Q = 7.

AHB and APB2 prescalers are ÷1, while ABP1 is ÷2.

| Clock | Expected (MHz) | Observed (MHz) | Pass/Fail |
|---|---:|---:|---|
| HCLK | 84 | 84 | Pass |
| PCLK1 | 42 | 42 | Pass |
| PCLK2 | 84 | 84 | Pass |
| TIM APB1 | 84 | 84 | Pass |
| TIM APB2 | 84 | 84 | Pass |

## 4. PLL with HSE source

Configuration: `clock_init(PLL_CLOCK, HSE_CLOCK)`

PLL: M = 25, N = 336, P = 4, Q = 7. HSE = 25 MHz.

AHB and APB2 prescalers are ÷1, while ABP1 is ÷2.

| Clock | Expected (MHz) | Observed (MHz) | Pass/Fail |
|---|---:|---:|---|
| HCLK | 84 | 84 | Pass |
| PCLK1 | 42 | 42 | Pass |
| PCLK2 | 84 | 84 | Pass |
| TIM APB1 | 84 | 84 | Pass |
| TIM APB2 | 84 | 84 | Pass |

## Verification procedure

1. Disconnect motor power.
2. Build and flash the Debug firmware.
3. Verify `clock_init()` returns `CLOCK_OK`.
4. Check `RCC->CFGR.SWS`, `RCC->CR` readiness flags.
5. Inspect the five calculated clock frequencies in the VS Code debugger.
6. Record observed values and mark each test.

## Notes and limitations

- To read from flash memory the LATENCY need to be written to flash register depending on operating voltage and CPU (HCLK) frequency (set to maximum 84 MHz) see table 6 and table 20 in reference manual.
- There is a descrepancy between the `FLASH_ACR_LATENCY_Msk` in the `stm32f401xc.h` and the actual register. The register has 4 bit while the mask covers only 3 bits. I do not care I only need latency of 2 and therefore only 2 bits.
- The latency depends on HCLK and operating voltage. I assumed voltage of 3.3V.
- The observed frequency values from the clock-driver getters are software calculations based on register configuration not measurements of physical clock frequency.
- PLL-derived 48 MHz is the calculated USB clock. Its frequency accuracy has not yet been verified.

## Overall result

| Configuration | Result |
|---|---|
| HSI | Pass |
| HSE | Pass |
| PLL from HSI | Pass |
| PLL from HSE | Pass |
| Actual frequencies with osciliscope | Not tested |
