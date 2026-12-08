/*
 * delay.c
 *
 *  Created on: Nov 24, 2026
 *      Author: ianhouston
 */

#include "delay.h"
#include "stm32f4xx.h"

void delay(uint32_t ms)  //create a milli-second delay
	{
	SysTick->LOAD=16000-1;
	SysTick->VAL=0;
	SysTick->CTRL=0x5;
	for (int i=0;i<ms;i++){
		while(!(SysTick->CTRL &0x10000)){}
	}
	SysTick->CTRL=0;

	}
