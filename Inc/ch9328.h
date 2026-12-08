/*
 * ch9238.h
 *
 *  Created on: Nov 24, 2026
 *      Author: ianhouston
 */

#ifndef CH9328_H_
#define CH9328_H_

#include "stm32f4xx.h"
#include "delay.h"
#include "uart.h"
#include <stdbool.h>

#ifndef ENABLE_CH9328_DEBUG
#define ENABLE_CH9328_DEBUG false
#endif

#if (ENABLE_CH9328_DEBUG == true)
void debug_ch9328_init(void);
void debug_ch9328(const char *str);
#endif

void ch9328_printstr(const char *str);

#endif /* CH9328_H_ */
