#include "stm32f4xx.h"
#include "fpu.h"
#include "i2c.h"
#include "LiquidCrystal_PCF8574.h"
#include "uart.h"
#include "mfrc522.h"
#include "ch9328.h"
#include "delay.h"
#include "keypad.h"
#include "login_display.h"
#include "login_store.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define PIN_COMPLETION_DELAY_MS 500U
#define LOGIN_ATTEMPT_TIMEOUT_MS 10000U
#define ADMIN_IDLE_TIMEOUT_MS 15000U
#define RESULT_DISPLAY_MS 1200U
#define LOGIN_TIMER_CLOCK_HZ 16000000U
#define MILLISECONDS_PER_SECOND 1000U

_Static_assert(CARD_ID_HEX_LENGTH == 2U * CARD_ID_LEN,
               "Stored card ID must fit the MFRC522 response");

typedef enum
{
	USER_READ,
	ADMIN_SETUP,
	ADMIN_AUTH,
	ADMIN_MENU,
	ADMIN_WRITE,
	ADMIN_DEL,
	ADMIN_DEL_CONFIRM,
	SHOW_RESULT
} user_mode_t;

static uint8_t rfid_exchange_buffer[MFRC522_MAX_LEN];
static struct loginCombo currLogin;
static user_mode_t userMode = USER_READ;
static size_t pin_digits_entered;
static uint32_t attempt_started_ms;
static uint32_t pin_completed_ms;
static bool pin_hold_active;
static uint32_t mode_activity_ms;
static size_t selected_slot = LOGIN_NO_SLOT;

static void init_login_clock(void);
static void show_initial_prompt(void);
static void show_login_prompt(void);
static void poll_login_inputs(void);
static void poll_admin_menu(void);
static status_t poll_rfid(void);
static inline void get_array_hex(const uint8_t *array, char *buffer, size_t length);

int main(void)
{
	// setup PB8 and PB9 for I2C and initialize the LCD
	i2c_init();
	lcd_init();
	lcd_clear();
	fpu_enable();
	uart_init();
#if (ENABLE_CH9328_DEBUG == true)
	debug_ch9328_init();
#endif
	mfrc522_init();
	delay(100U);
	keypad_init();
	init_login_clock();
	show_initial_prompt();

	for (;;)
	{
#if (ENABLE_CH9328_DEBUG == true)
		debug_ch9328("Hello World!");
#endif
		switch (userMode)
		{
			case USER_READ:
			case ADMIN_SETUP:
			case ADMIN_AUTH:
			case ADMIN_WRITE:
				poll_login_inputs();
				break;

			case ADMIN_MENU:
			case ADMIN_DEL:
			case ADMIN_DEL_CONFIRM:
				poll_admin_menu();
				break;

			case SHOW_RESULT:
				if ((TIM2->CNT - mode_activity_ms) >= RESULT_DISPLAY_MS)
				{
					show_initial_prompt();
				}
				break;

			default:
				show_initial_prompt();
				break;
		}
	}
}

/* use TIM2 for elapsed time while delay() uses SysTick */
static void init_login_clock(void)
{
	RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
	(void)RCC->APB1ENR;
	TIM2->CR1 = 0U;
	TIM2->PSC = (LOGIN_TIMER_CLOCK_HZ / MILLISECONDS_PER_SECOND) - 1U;
	TIM2->ARR = UINT32_MAX;
	TIM2->EGR = TIM_EGR_UG;
	TIM2->SR = 0U;
	TIM2->CR1 = TIM_CR1_CEN;
}

static void show_initial_prompt(void)
{
	userMode = admin_login_configured() ? USER_READ : ADMIN_SETUP;
	show_login_prompt();
}

static void show_login_prompt(void)
{
	login_display_mode_t mode = LOGIN_DISPLAY_USER;

	if (userMode == ADMIN_SETUP)
	{
		mode = LOGIN_DISPLAY_ADMIN_SETUP;
	}
	else if (userMode == ADMIN_AUTH)
	{
		mode = LOGIN_DISPLAY_ADMIN_AUTH;
	}
	else if (userMode == ADMIN_WRITE)
	{
		mode = LOGIN_DISPLAY_ADD;
	}

	login_display_prompt(mode, currLogin.full_pin, pin_digits_entered,
	                     pin_hold_active, currLogin.card_id[0] != '\0');
}

static void reset_attempt(void)
{
	clear_login(&currLogin);
	pin_digits_entered = 0U;
	pin_hold_active = false;
}

static void show_result(const char *first_line, const char *second_line)
{
	reset_attempt();
	userMode = SHOW_RESULT;
	login_display_screen(first_line, second_line);
	mode_activity_ms = TIM2->CNT;
}

static void send_confirmation_ch9328(size_t slot)
{
	char message[] = "User 00 logged in";
	char *const digits = &message[sizeof "User " - 1U];

	login_display_slot_digits(digits, slot);
	if (slot < 10U)
	{
		memmove(digits, &digits[1], sizeof "0 logged in");
	}
	ch9328_printstr(message);
}

static void poll_admin_menu(void)
{
	const char key = keypad_poll();
	const uint32_t now = TIM2->CNT;

	if ((now - mode_activity_ms) >= ADMIN_IDLE_TIMEOUT_MS)
	{
		show_result("Admin timed out", "");
		return;
	}
	if (key == '\0')
	{
		return;
	}
	if (key == '*')
	{
		show_result("Admin exited", "");
		return;
	}

	mode_activity_ms = now;
	if (userMode == ADMIN_MENU)
	{
		if (key == '1')
		{
			userMode = ADMIN_WRITE;
			show_login_prompt();
		}
		else if (key == '2')
		{
			userMode = ADMIN_DEL;
			selected_slot = find_user_slot(ADMIN_SLOT, true);
			login_display_delete_prompt(selected_slot, false);
		}
	}
	else if (userMode == ADMIN_DEL)
	{
		if (selected_slot == LOGIN_NO_SLOT)
		{
			return;
		}
		if ((key == '2') || (key == '8'))
		{
			selected_slot = find_user_slot(selected_slot, key == '8');
			login_display_delete_prompt(selected_slot, false);
		}
		else if (key == '#')
		{
			userMode = ADMIN_DEL_CONFIRM;
			login_display_delete_prompt(selected_slot, true);
		}
	}
	else if (key == '#')
	{
		if (delete_login(selected_slot))
		{
			char detail[] = "Slot 00";
			login_display_slot_digits(&detail[sizeof "Slot " - 1U], selected_slot);
			show_result("User deleted", detail);
		}
		else
		{
			show_result("Slot unavailable", "");
		}
	}
}

static void submit_login(void)
{
	if (userMode == ADMIN_SETUP)
	{
		const login_status_t status = provision_admin_login(&currLogin);
		if (status == LOGIN_OK)
		{
			show_result("Admin saved", "Slot 00");
		}
		else
		{
			show_result("Setup failed", login_display_error_text(status));
		}
		return;
	}

	const login_report_t currReport = (userMode == ADMIN_WRITE)
	                                ? write_login(&currLogin)
	                                : check_login(&currLogin);

	if (currReport.status != LOGIN_OK)
	{
		const char *title = "Login failed";
		if (userMode == ADMIN_WRITE)
		{
			title = "Add failed";
		}
		else if (userMode == ADMIN_AUTH)
		{
			title = "Admin auth fail";
		}
		show_result(title, login_display_error_text(currReport.status));
		return;
	}

	if (userMode == ADMIN_AUTH)
	{
		if (currReport.slot == ADMIN_SLOT)
		{
			reset_attempt();
			userMode = ADMIN_MENU;
			login_display_screen("Admin menu *Exit", "1 Add  2 Delete");
			mode_activity_ms = TIM2->CNT;
		}
		else
		{
			show_result("Admin required", "Use admin card");
		}
		return;
	}

	char detail[] = "Slot 00";
	login_display_slot_digits(&detail[sizeof "Slot " - 1U], currReport.slot);
	if (userMode == ADMIN_WRITE)
	{
		show_result("User added", detail);
	}
	else
	{
		show_result("Login OK", detail);
		send_confirmation_ch9328(currReport.slot);
	}
}

static bool expire_attempt(void)
{
	const bool card_ready = (currLogin.card_id[0] != '\0');
	const uint32_t now = TIM2->CNT;

	if ((pin_digits_entered == PIN_LENGTH) && card_ready)
	{
		return false;
	}
	if ((pin_digits_entered != 0U) || card_ready)
	{
		if ((now - attempt_started_ms) < LOGIN_ATTEMPT_TIMEOUT_MS)
		{
			return false;
		}
	}
	else if ((userMode == USER_READ) || (userMode == ADMIN_SETUP) ||
	         ((now - mode_activity_ms) < ADMIN_IDLE_TIMEOUT_MS))
	{
		return false;
	}

	show_result("Timed out", "Try again");
	return true;
}

static void poll_login_inputs(void)
{
	const bool was_holding_pin = pin_hold_active;
	bool display_changed = false;

	if (expire_attempt())
	{
		return;
	}

	if (pin_digits_entered < PIN_LENGTH)
	{
		const char key = keypad_poll();
		if (expire_attempt())
		{
			return;
		}
		const bool empty = (pin_digits_entered == 0U) && (currLogin.card_id[0] == '\0');
		if ((key == '*') && ((userMode != USER_READ) || !empty))
		{
			show_result("Cancelled", "");
			return;
		}
		if ((key == '#') && (userMode == USER_READ) && empty)
		{
			userMode = ADMIN_AUTH;
			mode_activity_ms = TIM2->CNT;
			show_login_prompt();
			return;
		}
		if ((key >= '0') && (key <= '9'))
		{
			const uint32_t now = TIM2->CNT;
			if (empty)
			{
				attempt_started_ms = now;
			}
			currLogin.full_pin[pin_digits_entered] = key;
			++pin_digits_entered;
			currLogin.full_pin[pin_digits_entered] = '\0';
			if (pin_digits_entered == PIN_LENGTH)
			{
				pin_hold_active = true;
			}
			display_changed = true;
		}
	}

	if (currLogin.card_id[0] == '\0')
	{
		const status_t status = poll_rfid();
		if (expire_attempt())
		{
			return;
		}
		if (status == MI_OK)
		{
			if (pin_digits_entered == 0U)
			{
				attempt_started_ms = TIM2->CNT;
			}
			get_array_hex(rfid_exchange_buffer, currLogin.card_id, CARD_ID_LEN);
			display_changed = true;
		}
	}

	if (was_holding_pin && ((TIM2->CNT - pin_completed_ms) >= PIN_COMPLETION_DELAY_MS))
	{
		pin_hold_active = false;
		display_changed = true;
	}
	if ((pin_digits_entered == PIN_LENGTH) && (currLogin.card_id[0] != '\0') && !pin_hold_active)
	{
		submit_login();
	}
	else if (display_changed)
	{
		show_login_prompt();
		if (pin_hold_active && !was_holding_pin)
		{
			pin_completed_ms = TIM2->CNT;
		}
	}
}

static status_t poll_rfid(void)
{
	status_t status = mfrc522_request(PICC_REQIDL, rfid_exchange_buffer);
	if (status == MI_OK)
	{
		status = mfrc522_anticoll(rfid_exchange_buffer);
	}
	return status;
}

static inline void get_array_hex(const uint8_t *array, char *buffer, size_t length)
{
	static const char digits[] = "0123456789ABCDEF";

	for (size_t i = 0U; i < length; ++i)
	{
		const uint8_t byte = array[i];
		buffer[2U * i] = digits[byte >> 4U];
		buffer[(2U * i) + 1U] = digits[byte & 0x0FU];
	}

	buffer[2U * length] = '\0';
}
