/*
 * ch9238.c
 *
 *  Created on: Nov 24, 2026
 *      Author: ianhouston
 */
#include "ch9328.h"

/* Sends a string to the CH9328 module */
void ch9328_printstr(const char *str)
{
	for (const char *i = str; *i != '\0'; ++i)
	{
		uart_write((uint8_t)*i);
		delay(20); /*Delay to prevent printing errors*/
	}
}

/* A couple of function for debugging the CH9328 module
 * with the integrated USER button on NUCLEO board and
 * MCU's own LED as data is sent through USART.
 */
#if (ENABLE_CH9328_DEBUG == true)

/* Enables USER button and LED on NUCLEO board */
void debug_ch9328_init(void)
{
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
	(void)RCC->AHB1ENR;                         // Let the clock enable take effect
	GPIOC->MODER &= ~GPIO_MODER_MODER13;        // PC13 input
	GPIOC->PUPDR &= ~GPIO_PUPDR_PUPDR13;        // Use the board's pull-up

	GPIOA->BSRR = GPIO_BSRR_BR5;                // Start with LD2 off
	GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER5) | GPIO_MODER_MODER5_0;
}

/* Prints a string of characters when the NUCLEO USER button is pressed.
 * It will send the given string on button down and blinks an LED
 *   while each character byte is being sent.
 */
void debug_ch9328(const char *str)
{
	static uint32_t stable_state = GPIO_IDR_ID13;
	static uint32_t previous_sample = GPIO_IDR_ID13;

	delay(20); /*Wait long enough for debounce*/
	uint32_t sample = GPIOC->IDR & GPIO_IDR_ID13;
	if ((sample == previous_sample) && (sample != stable_state))
	{
		stable_state = sample;
		if (stable_state == 0U)
		{
			GPIOA->ODR |= GPIO_ODR_OD5;
			ch9328_printstr(str);

			/*Toggle green LD2 after USART1 finishes sending the last byte.*/
			while ((USART1->SR & USART_SR_TC) == 0U){;}
			GPIOA->ODR &= ~GPIO_ODR_OD5;
		}
	}
	previous_sample = sample; /*Record current sample in previous sample for next loop*/
}

#endif /* ENABLE_CH9328_DEBUG */
