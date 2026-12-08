/*
 * login_store.h
 *
 *  Created on: Dec 7, 2026
 *      Author: ianhouston
 */

#ifndef LOGIN_STORE_H_
#define LOGIN_STORE_H_

#include <stdbool.h>
#include <stddef.h>

#define PIN_LENGTH 4U
#define CARD_ID_HEX_LENGTH 10U
#define MAX_USERS 16U
#define ADMIN_SLOT 0U
#define LOGIN_NO_SLOT MAX_USERS

struct loginCombo
{
	char full_pin[PIN_LENGTH + 1U];
	char card_id[CARD_ID_HEX_LENGTH + 1U];
};

typedef enum
{
	LOGIN_OK,
	LOGIN_WRONG_PIN,
	LOGIN_CARD_NOT_FOUND,
	LOGIN_DUPLICATE_CARD,
	LOGIN_TABLE_FULL,
	LOGIN_INVALID_FORMAT,
	LOGIN_ADMIN_ALREADY_SET
} login_status_t;

typedef struct
{
	login_status_t status;
	size_t slot; /* index in valid_logins on success, LOGIN_NO_SLOT otherwise */
} login_report_t;

login_report_t check_login(const struct loginCombo *login);
login_report_t write_login(const struct loginCombo *login);
void clear_login(struct loginCombo *login);
/* delete an occupied user slot while protecting the admin record */
bool delete_login(size_t slot);
bool admin_login_configured(void);
login_status_t provision_admin_login(const struct loginCombo *login);

/* find the next or previous occupied user slot, wrapping through the table */
size_t find_user_slot(size_t slot, bool forward);

#endif /* LOGIN_STORE_H_ */
