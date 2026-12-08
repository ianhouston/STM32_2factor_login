#include "i2c.h"
#include "stdio.h"
#include "delay.h"

#define PERIPHERAL_CLK_FREQ 16U
#define I2C1_SCL_FREQ_HZ 100000U

/* RM0383 18.6.8: in standard mode, both SCL phases last CCR PCLK1 cycles. */
#define I2C1_STANDARD_MODE_CCR ((PERIPHERAL_CLK_FREQ * 1000000U) / (2U * I2C1_SCL_FREQ_HZ)) //=80

/* RM0383 18.6.9: specifies TRISE as 1 us divided by the PCLK1 period, plus one. */
#define I2C1_STANDARD_MODE_TRISE (PERIPHERAL_CLK_FREQ + 1U)

void i2c_init(void)
{
RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN; //enable clock access to GPIOB
RCC->APB1ENR |= RCC_APB1ENR_I2C1EN; //enable i2c1 clock

GPIOB->MODER &= ~(GPIO_MODER_MODER8 | GPIO_MODER_MODER9);    // Clear PB8 and PB9 mode registers
GPIOB->MODER |= (GPIO_MODER_MODER8_1 | GPIO_MODER_MODER9_1); // Set PB8 and PB9 mode to AF

GPIOB->AFR[1] &= ~(GPIO_AFRH_AFSEL8 | GPIO_AFRH_AFSEL9);     // Clear PB8 and PB9 AF registers
GPIOB->AFR[1] |= (GPIO_AFRH_AFSEL8_2 | GPIO_AFRH_AFSEL9_2);  // Change PB8 and PB9 to AF4(I2C)

GPIOB->OTYPER |= (GPIO_OTYPER_OT8 | GPIO_OTYPER_OT9);        // Set open-drain for PB8 and PB9

GPIOB->PUPDR &= ~(GPIO_PUPDR_PUPD8 | GPIO_PUPDR_PUPD9);      // Clear PB8 and PB9 PUPD registers
GPIOB->PUPDR |= (GPIO_PUPDR_PUPD8_0 | GPIO_PUPDR_PUPD9_0);   // Enable pull up resistors for PB8 and PB9

I2C1->CR1 = I2C_CR1_SWRST;    	        // Software Reset on I2C
I2C1->CR1 &= ~I2C_CR1_SWRST;		        // Reset Release on I2C
I2C1->CR2 |= PERIPHERAL_CLK_FREQ;       // CR2 FREQ[5:0] expects PCLK1 in MHz
I2C1->CCR = I2C1_STANDARD_MODE_CCR;     // Calculated Value based on 16MHz
I2C1->TRISE = I2C1_STANDARD_MODE_TRISE; // Max rise time
I2C1->CR1 |= I2C_CR1_PE; 			    // Enable I2C
}

void lcd_write_i2c(char saddr,uint8_t *buffer, uint8_t length)
{	
	while (I2C1->SR2&I2C_SR2_BUSY);      //Wait until bus not busy
	I2C1->CR1 |= I2C_CR1_START;          //Generate start
	while (!(I2C1->SR1&I2C_SR1_SB)){;}	 //Wait until start is generated
	I2C1->DR = saddr<< 1;                //Send slave address
	while (!(I2C1->SR1&I2C_SR1_ADDR)){;} //Wait until address flag is set
	(void)I2C1->SR2;                     //Clear SR2

	/*Sending the data*/
	for (uint8_t i=0;i<length;i++) {
		I2C1->DR=buffer[i]; //Filling buffer with command or data
		while (!(I2C1->SR1 & I2C_SR1_BTF));
	 }

	I2C1->CR1 |= I2C_CR1_STOP; //Wait until transfer finished

}
