/*
 * login_store.c
 *
 *  Created on: Dec 7, 2026
 *      Author: ianhouston
 */

#include "login_store.h"
#include <string.h>

/* optional hardcoding of admin login skipping initial admin login creation */
#ifndef ADMIN_PIN
#define ADMIN_PIN ""
#endif
#ifndef ADMIN_CARD_ID
#define ADMIN_CARD_ID ""
#endif

/* assertions preventing undefined behavior
 * 	if hardcoded admin login above is wrong length.
 */
_Static_assert((sizeof ADMIN_PIN == 1U) || (sizeof ADMIN_PIN == PIN_LENGTH + 1U),
               "ADMIN_PIN must contain four digits");
_Static_assert((sizeof ADMIN_CARD_ID == 1U) ||
               (sizeof ADMIN_CARD_ID == CARD_ID_HEX_LENGTH + 1U),
               "ADMIN_CARD_ID must contain ten hex characters");

/* Creating list of recorded logins */
static struct loginCombo valid_logins[MAX_USERS] = {
	[ADMIN_SLOT] = { .full_pin = ADMIN_PIN, .card_id = ADMIN_CARD_ID }
};

static login_status_t get_loginCombo_status(const struct loginCombo *login);

/* Returns false if admin login is not valid */
bool admin_login_configured(void)
{
	return get_loginCombo_status(&valid_logins[ADMIN_SLOT]) == LOGIN_OK;
}

/* Checks and stores admin login upon startup */
login_status_t provision_admin_login(const struct loginCombo *login)
{
	if (admin_login_configured())
	{
		return LOGIN_ADMIN_ALREADY_SET;
	}
	if (get_loginCombo_status(login) != LOGIN_OK)
	{
		return LOGIN_INVALID_FORMAT;
	}

	for (size_t i = ADMIN_SLOT + 1U; i < MAX_USERS; ++i)
	{
		if (strncmp(valid_logins[i].card_id, login->card_id, sizeof login->card_id) == 0)
		{
			return LOGIN_DUPLICATE_CARD;
		}
	}

	valid_logins[ADMIN_SLOT] = *login;
	return LOGIN_OK;
}

/* Resets a login to empty passed by address */
void clear_login(struct loginCombo *login)
{
	*login = (struct loginCombo){0};
}

/* login slot occupied check */
static bool is_user_slot_occupied(size_t slot)
{
	return (slot > ADMIN_SLOT) && (slot < MAX_USERS) &&
	       (valid_logins[slot].card_id[0] != '\0');
}

/*  Scrolls through logins avoiding admin with
 * 	  direction of scrolling in forward argument.
 * 	Skips slot(s) if next slot is empty and
 * 	  returns LOGIN_NO_SLOT if logins is full.
 */
size_t find_user_slot(size_t slot, bool forward)
{
	for (size_t checked = 1U; checked < MAX_USERS; ++checked)
	{
		if (forward)
		{
			slot = (slot >= MAX_USERS - 1U) ? ADMIN_SLOT + 1U : slot + 1U;
		}
		else
		{
			slot = (slot <= ADMIN_SLOT + 1U) ? MAX_USERS - 1U : slot - 1U;
		}
		if (is_user_slot_occupied(slot))
		{
			return slot;
		}
	}
	// No empty slots were found
	return LOGIN_NO_SLOT;
}

/* Intermediary check to avoid deleting blank logins. */
bool delete_login(size_t slot)
{
	if (!is_user_slot_occupied(slot))
	{
		return false;
	}

	clear_login(&valid_logins[slot]);
	return true;
}


/* Generates a report with detailed status and slot for
 * 	the validity of the given login.
 * 	Will give a placeholder LOGIN_NO_SLOT
 * 	if the login does not work.
 */
login_report_t check_login(const struct loginCombo *login)
{
	// check for general formatting validity
	if (get_loginCombo_status(login) != LOGIN_OK)
	{
		return (login_report_t){ LOGIN_INVALID_FORMAT, LOGIN_NO_SLOT };
	}

	// check for wrong PIN if card if found
	for (size_t i = 0U; i < MAX_USERS; ++i)
	{
		const struct loginCombo *const saved = &valid_logins[i];
		if ((saved->card_id[0] != '\0') &&
		    (strncmp(saved->card_id, login->card_id, sizeof saved->card_id) == 0))
		{
			if (strncmp(saved->full_pin, login->full_pin, sizeof saved->full_pin) == 0)
			{
				return (login_report_t){ LOGIN_OK, i };
			}
			return (login_report_t){ LOGIN_WRONG_PIN, LOGIN_NO_SLOT };
		}
	}
	// returns wrong card if no login has that card
	return (login_report_t){ LOGIN_CARD_NOT_FOUND, LOGIN_NO_SLOT };
}

/* Attempts to write a new login to the login table
 * 	with checks and status reporting on login
 * 	on the success or unsuccess of write attempt.
 */
login_report_t write_login(const struct loginCombo *login)
{
	// check for general formatting validity
	if (get_loginCombo_status(login) != LOGIN_OK)
	{
		return (login_report_t){ LOGIN_INVALID_FORMAT, LOGIN_NO_SLOT };
	}

	// remember the first free slot while checking the entire table for duplicates.
	size_t free_slot = LOGIN_NO_SLOT;
	for (size_t i = 0U; i < MAX_USERS; ++i)
	{
		const struct loginCombo *const saved = &valid_logins[i];
		if (saved->card_id[0] == '\0')
		{
			if ((i != ADMIN_SLOT) && (free_slot == LOGIN_NO_SLOT))
			{
				free_slot = i;
			}
		}
		else if (strncmp(saved->card_id, login->card_id, sizeof saved->card_id) == 0)
		{
			return (login_report_t){ LOGIN_DUPLICATE_CARD, LOGIN_NO_SLOT };
		}
	}

	// check for full table status placeholder
	if (free_slot == LOGIN_NO_SLOT)
	{
		return (login_report_t){ LOGIN_TABLE_FULL, LOGIN_NO_SLOT };
	}

	// write login on success and return status
	valid_logins[free_slot] = *login;
	return (login_report_t){ LOGIN_OK, free_slot };
}

/* match the PIN and uppercase hexadecimal card ID produced by the main loop. */
static login_status_t get_loginCombo_status(const struct loginCombo *login)
{
	// avoid reading a NULL pointer
	if (login == NULL)
	{
		return LOGIN_INVALID_FORMAT;
	}

	// check PIN format
	for (size_t i = 0U; i < PIN_LENGTH; ++i)
	{
		const char digit = login->full_pin[i];
		if ((digit < '0') || (digit > '9'))
		{
			return LOGIN_INVALID_FORMAT;
		}
	}

	//check card format
	for (size_t i = 0U; i < CARD_ID_HEX_LENGTH; ++i)
	{
		const char digit = login->card_id[i];
		if (((digit < '0') || (digit > '9')) &&
		    ((digit < 'A') || (digit > 'F')))
		{
			return LOGIN_INVALID_FORMAT;
		}
	}

	// return status
	return ((login->full_pin[PIN_LENGTH] == '\0') &&
	        (login->card_id[CARD_ID_HEX_LENGTH] == '\0')) ? LOGIN_OK : LOGIN_INVALID_FORMAT;
}
