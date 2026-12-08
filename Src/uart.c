/*uart.c*/
#include "uart.h"
#include <stddef.h>

#define SYS_FREQ		16000000
#define APB2_CLK		SYS_FREQ

#define UART_BAUDRATE	9600 //Default Baud Rate for CH9328 from Adafruit

static void uart_set_baudrate(uint32_t periph_clk, uint32_t baudrate);

void uart_write(uint8_t ch)
{
	/*make sure transmitter data register is empty*/
		while(!(USART1->SR & USART_SR_TXE)){}
	    /*Write to transmit data register*/
		USART1->DR = (ch & 0xFF);
}

/* Printing full string to uart */
/*void uart_print(const char *str)
*{
*	if (str != NULL)
*	{
*		for (const char *character = str; *character != '\0'; ++character)
*		{
*			uart_write((uint8_t)*character);
*		}
*	}
*}*/

void uart_init(void)
{
	/*Enable clock access to GPIOA*/
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
	/*Enable clock access to USART1*/
	RCC->APB2ENR |=	RCC_APB2ENR_USART1EN;

	GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) /*Clear PA9 mode register*/
				| GPIO_MODER_MODER9_1;                 /*Set PA9 to AF mode*/

	GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) /*Clear PA9 AF register*/
	                 | (7U << GPIO_AFRH_AFSEL9_Pos);    /*Change PA9 to AF7(USART)*/

	/*Configure UART baud rate */
    uart_set_baudrate(APB2_CLK, UART_BAUDRATE);

	/*Configure transfer direction  (Transmit Enable) */
    USART1->CR1 = USART_CR1_TE; /* Transmit only */
    USART1->CR2 = 0U;
    USART1->CR3 = 0U;

	/*Enable USART Module (USART Enable)*/
    USART1->CR1 |= USART_CR1_UE; /*bit 13*/
}

static uint16_t compute_uart_bd(uint32_t periph_clk, uint32_t baudrate)
{
	return ((periph_clk + (baudrate/2U))/baudrate);
}


static void uart_set_baudrate(uint32_t periph_clk, uint32_t baudrate)
{
	USART1-> BRR = compute_uart_bd(periph_clk,baudrate);
}
