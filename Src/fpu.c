#include "stm32f4xx.h"

void fpu_enable(void)
{
 /*Enable floating point unit: Enable CP10 and CP11 according to data sheet*/
	SCB->CPACR |=(1<<20);
	SCB->CPACR |=(1<<21);
	SCB->CPACR |=(1<<22);
	SCB->CPACR |=(1<<23); //0b 0000 0000 1000 0000 0000 0000 0000 0000
}
