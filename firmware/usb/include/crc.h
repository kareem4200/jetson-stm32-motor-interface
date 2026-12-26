#ifndef CRC_H_
#define CRC_H_

#include "usb.h"
#include <stdint.h>
#include <stddef.h>

typedef enum {
    CRC_OK,
    CRC_ERROR,
} crc_status_t;

crc_status_t crc_init();
uint32_t crc_calculate(const uint32_t* buffer, const size_t word_count);
uint16_t crc_calculate_16(const uint8_t* buffer, const size_t byte_count);

#endif // CRC_H_