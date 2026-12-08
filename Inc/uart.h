/*uart.h*/
#ifndef __UART_H__
#define __UART_H__

#include "stm32f4xx.h"
#include <stdint.h>

void uart_init(void);
//void uart_print(const char *str);
void uart_write(uint8_t ch);
#endif
