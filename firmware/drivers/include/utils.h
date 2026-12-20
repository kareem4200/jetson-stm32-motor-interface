#ifndef UTILS_H_
#define UTILS_H_

#include <stdint.h>

void delay_init(void);
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);
int8_t signum(int8_t n);

#endif // UTILS_H_