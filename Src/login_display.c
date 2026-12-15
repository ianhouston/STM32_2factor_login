/*
 * login_display.c
 *
 *  Created on: Dec 7, 2026
 *      Author: ianhouston
 */

#include "login_display.h"
#include "LiquidCrystal_PCF8574.h"
#include <string.h>


#define PIN_FIELD_COLUMN 6U
#define LCD_COLUMNS 16U

_Static_assert(MAX_USERS <= 100U, "Login messages support two-digit slots");

/* Overwrites LCD row with new text */
static void write_lcd_line(int row, const char *text)
{
	char line[LCD_COLUMNS + 1U];
	const size_t length = strlen(text);
	const size_t copied = (length < LCD_COLUMNS) ? length : LCD_COLUMNS;

	memset(line, ' ', LCD_COLUMNS);
	memcpy(line, text, copied);
	line[LCD_COLUMNS] = '\0';
	setCursor(0, row);
	lcd_send_string(line);
}

/* Wrapper function for writing to both LCD rows */
void login_display_screen(const char *first_line, const char *second_line)
{
	write_lcd_line(0, first_line);
	write_lcd_line(1, second_line);
}

/* Updates LCD display for the 4 modes requiring login input
 * 1. startup admin login creation
 * 2. user logins to send to CH9328 (DEFAULT)
 * 3. admin authentification into admin control
 * 4. admin adding logins
 * */
void login_display_prompt(login_display_mode_t mode, const char *pin, size_t pin_length,
                          bool show_full_pin, bool card_ready)
{
	// templates for row 1 and 2
	char mode_line[] = "Login P:-- C:--";
	char pin_line[PIN_FIELD_COLUMN + PIN_LENGTH + 1U];

	// default is LOGIN_DISPLAY_USER for user logins to send to CH9328
	// startup admin login creation
	if (mode == LOGIN_DISPLAY_ADMIN_SETUP)
	{
		if ((pin_length == 0U) && !card_ready)
		{
			login_display_screen("Set admin slot 0", "Enter PIN + card");
			return;
		}
		memcpy(mode_line, "Setup", sizeof "Setup" - 1U);
	}
	// admin authentification into admin control
	else if (mode == LOGIN_DISPLAY_ADMIN_AUTH)
	{
		memcpy(mode_line, "Admin", sizeof "Admin" - 1U);
	}
	// admin adding logins
	else if (mode == LOGIN_DISPLAY_ADD)
	{
		memcpy(mode_line, "Add  ", sizeof "Add  " - 1U);
	}

	// updates mode line showing PIN is entered
	if (pin_length == PIN_LENGTH)
	{
		memcpy(&mode_line[sizeof "Login P:" - 1U], "OK", sizeof "OK" - 1U);
	}
	// updates mode line showing card is scanned
	if (card_ready)
	{
		memcpy(&mode_line[sizeof "Login P:-- C:" - 1U], "OK", sizeof "OK" - 1U);
	}

	// writing current PIN entry to second row (pin_line)
	memset(pin_line, ' ', PIN_FIELD_COLUMN);
	memset(&pin_line[PIN_FIELD_COLUMN], '*', PIN_LENGTH);
	if ((pin_length <= PIN_LENGTH) && ((pin_length < PIN_LENGTH) || show_full_pin))
	{
		const size_t start = PIN_FIELD_COLUMN + PIN_LENGTH - pin_length;
		memcpy(&pin_line[start], pin, pin_length);
	}
	pin_line[PIN_FIELD_COLUMN + PIN_LENGTH] = '\0';

	// check if default mode
	const bool idle = (mode == LOGIN_DISPLAY_USER) && (pin_length == 0U) && !card_ready;
	// send update to LCD screen
	login_display_screen(idle ? "Login     #Admin" : mode_line, pin_line);
}

/* convert login slot integer to 2 characters
 * 	and appends them directly to target buffer
 * 	for printing to LCD or CH9328.
 */
void login_display_slot_digits(char *digits, size_t slot)
{
	digits[0] = (char)('0' + (int)(slot / 10U));
	digits[1] = (char)('0' + (int)(slot % 10U));
}

/* Alternative login delete screen for admins */
void login_display_delete_prompt(size_t slot, bool confirming)
{
	// Check if no non-admin users exist
	if (slot == LOGIN_NO_SLOT)
	{
		login_display_screen("No users", "*Exit");
		return;
	}

	// prepare buffer with correct slot for LCD display
	char title[] = "Delete slot 00?";
	login_display_slot_digits(&title[sizeof "Delete slot " - 1U], slot);

	// both prompts to choose and confirm deletion
	if (confirming)
	{
		login_display_screen(title, "#Yes      *Exit");
	}
	else
	{
		title[sizeof "Delete slot 00" - 1U] = '\0';
		login_display_screen(title, "2/8 #Pick *Exit");
	}
}

/* Refactored function for getting error description from status */
const char *login_display_error_text(login_status_t status)
{
	switch (status)
	{
		case LOGIN_WRONG_PIN:
			return "Wrong PIN";
		case LOGIN_CARD_NOT_FOUND:
			return "Unknown card";
		case LOGIN_DUPLICATE_CARD:
			return "Card already set";
		case LOGIN_TABLE_FULL:
			return "User table full";
		case LOGIN_INVALID_FORMAT:
			return "Invalid input";
		case LOGIN_ADMIN_ALREADY_SET:
			return "Admin is set";
		default:
			return "Try again";
	}
}
