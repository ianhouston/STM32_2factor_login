/*
 * keypad.c
 *
 *  Created on: Nov 27, 2026
 *      Author: ianhouston
 */
#include "keypad.h"

#include <stdbool.h>
#include "delay.h"
#include "stm32f4xx.h"

#define KEYPAD_ROW_COUNT 4U
#define KEYPAD_COLUMN_COUNT 4U
#define KEYPAD_ROW_SETTLE_MS 1U
/* Six matching scans span five full scans, or about 20 ms. */
#define KEYPAD_DEBOUNCE_SCANS 6U

typedef struct
{
	GPIO_TypeDef *port;
	uint32_t drive_low;
	uint32_t release;
} keypad_row_t;

static char candidate_key;
static uint32_t matching_scans;
static bool ready_for_press;

void keypad_init(void)
{
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
	(void)RCC->AHB1ENR;

	/* Release all rows before enabling their open-drain outputs. */
	GPIOA->BSRR = GPIO_BSRR_BS0 | GPIO_BSRR_BS1 | GPIO_BSRR_BS4;
	GPIOB->BSRR = GPIO_BSRR_BS0;
	GPIOA->OTYPER |= GPIO_OTYPER_OT0 | GPIO_OTYPER_OT1 | GPIO_OTYPER_OT4;
	GPIOB->OTYPER |= GPIO_OTYPER_OT0;
	GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD0 | GPIO_PUPDR_PUPD1 | GPIO_PUPDR_PUPD4);
	GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD0;
	GPIOA->MODER = (GPIOA->MODER & ~(GPIO_MODER_MODER0 | GPIO_MODER_MODER1 | GPIO_MODER_MODER4))
	             | (GPIO_MODER_MODER0_0 | GPIO_MODER_MODER1_0 | GPIO_MODER_MODER4_0);
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODER0) | GPIO_MODER_MODER0_0;

	/* A pressed key pulls its column low when its row is selected. */
	GPIOC->MODER &= ~(GPIO_MODER_MODER2 | GPIO_MODER_MODER3 | GPIO_MODER_MODER6 | GPIO_MODER_MODER7);
	GPIOC->PUPDR = (GPIOC->PUPDR & ~(GPIO_PUPDR_PUPD2 | GPIO_PUPDR_PUPD3 | GPIO_PUPDR_PUPD6 | GPIO_PUPDR_PUPD7))
	             | (GPIO_PUPDR_PUPD2_0 | GPIO_PUPDR_PUPD3_0 | GPIO_PUPDR_PUPD6_0 | GPIO_PUPDR_PUPD7_0);

	candidate_key = '\0';
	matching_scans = 0U;
	ready_for_press = true;
}

static bool keypad_scan(char *key)
{
	/* R1 to R4, C1 to C4, in the order printed on the keypad. */
	static const keypad_row_t rows[KEYPAD_ROW_COUNT] = {
		{ GPIOA, GPIO_BSRR_BR0, GPIO_BSRR_BS0 },
		{ GPIOA, GPIO_BSRR_BR1, GPIO_BSRR_BS1 },
		{ GPIOA, GPIO_BSRR_BR4, GPIO_BSRR_BS4 },
		{ GPIOB, GPIO_BSRR_BR0, GPIO_BSRR_BS0 }
	};
	static const uint32_t columns[KEYPAD_COLUMN_COUNT] = {
		GPIO_IDR_ID2, GPIO_IDR_ID3, GPIO_IDR_ID6, GPIO_IDR_ID7
	};
	static const char keys[KEYPAD_ROW_COUNT][KEYPAD_COLUMN_COUNT] = {
		{ '1', '2', '3', 'A' },
		{ '4', '5', '6', 'B' },
		{ '7', '8', '9', 'C' },
		{ '*', '0', '#', 'D' }
	};
	uint32_t pressed_count = 0U;
	*key = '\0';

	for (uint32_t row = 0U; row < KEYPAD_ROW_COUNT; ++row)
	{
		rows[row].port->BSRR = rows[row].drive_low;
		delay(KEYPAD_ROW_SETTLE_MS);
		const uint32_t inputs = GPIOC->IDR;
		rows[row].port->BSRR = rows[row].release;

		for (uint32_t column = 0U; column < KEYPAD_COLUMN_COUNT; ++column)
		{
			if ((inputs & columns[column]) == 0U)
			{
				*key = keys[row][column];
				++pressed_count;
			}
		}
	}

	return (pressed_count <= 1U);
}

char keypad_poll(void)
{
	char key;
	char pressed = '\0';

	if (!keypad_scan(&key))
	{
		/* Reject multiple keys and require a clean release before rearming. */
		matching_scans = 0U;
		ready_for_press = false;
	}
	else
	{
		if (key != candidate_key)
		{
			candidate_key = key;
			matching_scans = 0U;
		}

		if (matching_scans < KEYPAD_DEBOUNCE_SCANS)
		{
			++matching_scans;
		}

		if (matching_scans == KEYPAD_DEBOUNCE_SCANS)
		{
			if ((key != '\0') && ready_for_press)
			{
				pressed = key;
			}
			ready_for_press = (key == '\0');
		}
	}

	return pressed;
}
