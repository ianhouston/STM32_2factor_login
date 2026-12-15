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

/* Holds register addresses to control a row of keypad */
typedef struct
{
	GPIO_TypeDef *port;
	uint32_t drive_low;
	uint32_t release;
} keypad_row_t;

// holds the latest detected key going through debouncing
static char candidate_key;
// number of raw input scans for debouncing
static uint32_t matching_scans;
static bool ready_for_press;

/* Uses open-drain row outputs to pull-up resistors on column inputs.
 * This prevents short circuits when multiple keys are pressed.
 */
void keypad_init(void)
{
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
	(void)RCC->AHB1ENR;

	// release all rows before enabling their open-drain outputs.
	GPIOA->BSRR = GPIO_BSRR_BS0 | GPIO_BSRR_BS1 | GPIO_BSRR_BS4;
	GPIOB->BSRR = GPIO_BSRR_BS0;
	// open-drain mode on all row outputs
	GPIOA->OTYPER |= GPIO_OTYPER_OT0 | GPIO_OTYPER_OT1 | GPIO_OTYPER_OT4;
	GPIOB->OTYPER |= GPIO_OTYPER_OT0;
	// disable pull-up/pull-down resistors on rows
	GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD0 | GPIO_PUPDR_PUPD1 | GPIO_PUPDR_PUPD4);
	GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD0;
	// set all rows to output mode
	GPIOA->MODER = (GPIOA->MODER & ~(GPIO_MODER_MODER0 | GPIO_MODER_MODER1 | GPIO_MODER_MODER4))
	             | (GPIO_MODER_MODER0_0 | GPIO_MODER_MODER1_0 | GPIO_MODER_MODER4_0); //0b01
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODER0)
				 | (GPIO_MODER_MODER0_0); //0b01

	// A pressed key pulls its column low when its row is selected.
	// set all columns to input
	GPIOC->MODER &= ~(GPIO_MODER_MODER2 | GPIO_MODER_MODER3 | GPIO_MODER_MODER6 | GPIO_MODER_MODER7);
	// use pull-up resistors for column inputs
	GPIOC->PUPDR = (GPIOC->PUPDR & ~(GPIO_PUPDR_PUPD2 | GPIO_PUPDR_PUPD3 | GPIO_PUPDR_PUPD6 | GPIO_PUPDR_PUPD7))
	             | (GPIO_PUPDR_PUPD2_0 | GPIO_PUPDR_PUPD3_0 | GPIO_PUPDR_PUPD6_0 | GPIO_PUPDR_PUPD7_0); // 0b01

	// initalize debounce variables to defaults
	candidate_key = '\0';
	matching_scans = 0U;
	ready_for_press = true;
}

/* Uses a key lookup table and row/column control register tables
 * 	to abstract key polling for keypad_poll to just a character argument.
 */
static bool keypad_scan(char *key)
{
	// ROW1 to ROW4 control registers table
	static const keypad_row_t rows[KEYPAD_ROW_COUNT] = {
		{ GPIOA, GPIO_BSRR_BR0, GPIO_BSRR_BS0 },
		{ GPIOA, GPIO_BSRR_BR1, GPIO_BSRR_BS1 },
		{ GPIOA, GPIO_BSRR_BR4, GPIO_BSRR_BS4 },
		{ GPIOB, GPIO_BSRR_BR0, GPIO_BSRR_BS0 }
	};
	// read input registers in order of COL1 to COL4
	static const uint32_t columns[KEYPAD_COLUMN_COUNT] = {
		GPIO_IDR_ID2, GPIO_IDR_ID3, GPIO_IDR_ID6, GPIO_IDR_ID7
	};
	// key character lookup table
	static const char keys[KEYPAD_ROW_COUNT][KEYPAD_COLUMN_COUNT] = {
		{ '1', '2', '3', 'A' },
		{ '4', '5', '6', 'B' },
		{ '7', '8', '9', 'C' },
		{ '*', '0', '#', 'D' }
	};
	// number of keys pressed at once
	uint32_t pressed_count = 0U;
	// reset argument passed key
	*key = '\0';

	// drives each row individually for column input check
	for (uint32_t row = 0U; row < KEYPAD_ROW_COUNT; ++row)
	{
		// drive selected row LOW
		rows[row].port->BSRR = rows[row].drive_low;
		delay(KEYPAD_ROW_SETTLE_MS);
		// grab list of column input values while row LOW
		const uint32_t inputs = GPIOC->IDR;
		// release selected row back to normal state
		rows[row].port->BSRR = rows[row].release;

		// checks if any column got input
		for (uint32_t column = 0U; column < KEYPAD_COLUMN_COUNT; ++column)
		{
			if ((inputs & columns[column]) == 0U) //key was pressed
			{
				// write associated key char from lookup table
				*key = keys[row][column];
				++pressed_count;
			}
		}
	}
	// return true if one or no keys are pressed
	// return false if multiple keys are pressed
	return (pressed_count <= 1U);
}

/* Return a key once per debounced press, or '\0' if there is no new press. */
char keypad_poll(void)
{
	char key;
	char pressed = '\0';

	// catch multiple key presses at same time
	if (!keypad_scan(&key))
	{
		// reject simultaneous presses until all keys are released
		matching_scans = 0U;
		ready_for_press = false;
	}
	else // either no key or one key pressed
	{
		// restart the debounce count when the key changes or is released
		if (key != candidate_key)
		{
			candidate_key = key;
			matching_scans = 0U;
		}
		// count consecutive matching scans up to the debounce threshold
		if (matching_scans < KEYPAD_DEBOUNCE_SCANS)
		{
			++matching_scans;
		}
		// get key after successful debounce
		if (matching_scans == KEYPAD_DEBOUNCE_SCANS)
		{
			// report a stable press only once, even if the key stays down
			if ((key != '\0') && ready_for_press)
			{
				pressed = key;
			}
			// accept another press only after a stable release
			ready_for_press = (key == '\0');
		}
	}

	return pressed;
}
