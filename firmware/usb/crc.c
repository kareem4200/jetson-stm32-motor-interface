#include "crc.h"
#include "stm32f4xx.h"
#include <stdint.h>

static const uint16_t polynomial = 0x1021;

crc_status_t crc_init() {

    RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;
    CRC->CR |= CRC_CR_RESET;

    return CRC_OK;
}

uint32_t crc_calculate(const uint32_t* buffer, const size_t word_count) {
    uint32_t res = 0;

    CRC->CR |= CRC_CR_RESET;

    for (size_t idx = 0U; idx < word_count; idx++) {
        CRC->DR = buffer[idx];
    }

    res = CRC->DR;

    return res;
}

uint16_t crc_calculate_16(const uint8_t* buffer, const size_t byte_count) {

    uint16_t crc = 0xFFFF;

    if (buffer != NULL) {

        for (size_t byte_idx = 0; byte_idx < byte_count; byte_idx++) {

            crc ^= (uint16_t)(buffer[byte_idx] << 8);

            for (size_t idx = 0; idx < 8U; idx++) {
                if ((crc & 0x8000) == 0x8000) {
                    crc = (uint16_t)((crc << 1) ^ polynomial);
                } else {
                    crc <<= 1;
                }
            }
        }
    } else {
        // Null pointer detected
    }

    return crc;
}
