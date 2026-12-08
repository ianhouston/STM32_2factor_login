/*
 * login_display.h
 *
 *  Created on: Dec 7, 2026
 *      Author: ianhouston
 */

#ifndef LOGIN_DISPLAY_H_
#define LOGIN_DISPLAY_H_

#include "login_store.h"

typedef enum
{
	LOGIN_DISPLAY_USER,
	LOGIN_DISPLAY_ADMIN_SETUP,
	LOGIN_DISPLAY_ADMIN_AUTH,
	LOGIN_DISPLAY_ADD
} login_display_mode_t;

void login_display_screen(const char *first_line, const char *second_line);
void login_display_prompt(login_display_mode_t mode, const char *pin, size_t pin_length,
                          bool show_full_pin, bool card_ready);
void login_display_delete_prompt(size_t slot, bool confirming);
const char *login_display_error_text(login_status_t status);

/* write two decimal digits to a caller-provided field of at least two bytes */
void login_display_slot_digits(char *digits, size_t slot);

#endif /* LOGIN_DISPLAY_H_ */
