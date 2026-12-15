#include "stm32f4xx.h"
#include "fpu.h"
#include "i2c.h"
#include "LiquidCrystal_PCF8574.h"
#include "uart.h"
#include "mfrc522.h"
#include "ch9328.h"
#include "delay.h" //NOT USED IN MAIN.C!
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

/* Assertion to avoid undefined behavior from incompatible card hex lengths */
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

// Holds RFID SPI communication data
static uint8_t rfid_exchange_buffer[MFRC522_MAX_LEN];
// Holds current login yet to be processsed
static struct loginCombo currLogin;
// Current mode of operation
static user_mode_t userMode = USER_READ;
// Number of pins entered during login
static size_t pin_digits_entered;
// Current time tracked for timeout
static uint32_t attempt_started_ms;
// Current time tracked for full pin display delay
static uint32_t pin_completed_ms;
// Flag to hold PIN on display for PIN_COMPLETION_DELAY_MS 0.5s
static bool pin_hold_active;
// Tracking time within a mode like show_result
static uint32_t mode_activity_ms;
// Holds a selected slot while iterating through valid_logins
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
	// Enable floating point units for MCU
	fpu_enable();
	// Enable uart for CH9328
	uart_init();
#if (ENABLE_CH9328_DEBUG == true)
	debug_ch9328_init();
#endif
	// Start RFID reader with necessary delay
	mfrc522_init();
	delay(100U);
	// Start keypad
	keypad_init();
	// Start TIM2 to use for login timeout and delays
	init_login_clock();
	// Check if admin login configured
	show_initial_prompt();

	for (;;)
	{
#if (ENABLE_CH9328_DEBUG == true)
		debug_ch9328("Hello World!");
#endif
		switch (userMode)
		{
			// Modes requiring logins
			case USER_READ:
			case ADMIN_SETUP:
			case ADMIN_AUTH:
			case ADMIN_WRITE:
				poll_login_inputs();
				break;
			// Admin modes not requiring logins
			case ADMIN_MENU:
			case ADMIN_DEL:
			case ADMIN_DEL_CONFIRM:
				poll_admin_menu();
				break;
			// Shows result of login attempt
			case SHOW_RESULT:
				// Check if result showed for 1.2s yet
				if ((TIM2->CNT - mode_activity_ms) >= RESULT_DISPLAY_MS)
				{
					// return to login prompt after showing result
					show_initial_prompt();
				}
				break;
			// Reverts to admin login check to USER_READ in undefined behavior
			default:
				show_initial_prompt();
				break;
		}
	}
}

/* use TIM2 for elapsed time while delay() uses SysTick.
 * This makes parallel actions in login possible unlike delay().
 */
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

/* swaps between default user login and admin config at startup
 * 	depending on if admin login was hardcoded or not.
 */
static void show_initial_prompt(void)
{
	userMode = admin_login_configured() ? USER_READ : ADMIN_SETUP;
	show_login_prompt();
}

/* swaps between login display types depending on user mode */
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

	// show appropriate login prompt format
	login_display_prompt(mode, currLogin.full_pin, pin_digits_entered,
	                     pin_hold_active, currLogin.card_id[0] != '\0');
}

/* Resets login after timeout or completed login process */
static void reset_attempt(void)
{
	clear_login(&currLogin);
	pin_digits_entered = 0U;
	pin_hold_active = false;
}

/* Shows the result of a login attempt on LCD for 1.2s and resets login */
static void show_result(const char *first_line, const char *second_line)
{
	// prepare for new login attempt
	reset_attempt();
	// show login result
	userMode = SHOW_RESULT;
	login_display_screen(first_line, second_line);
	// get current time for 1.2s result display delay
	mode_activity_ms = TIM2->CNT;
}

/* Formats CH9328 output with user slot detail */
static void send_confirmation_ch9328(size_t slot)
{
	// make template buffer for CH9328 output
	char message[] = "User 00 logged in";
	char *const digits = &message[sizeof "User " - 1U];

	// change "00" in output buffer to user slot
	login_display_slot_digits(digits, slot);
	if (slot < 10U)
	{
		memmove(digits, &digits[1], sizeof "0 logged in");
	}

	// send output
	ch9328_printstr(message);
}

/* Special menus for admin NOT requiring login input
 * 1. choose whether to add or delete login
 * 2. choose to a login to delete
 * 3. confirm login deletion for safety
 */
static void poll_admin_menu(void)
{
	// parse keypad input and reset timeout timer
	const char key = keypad_poll();
	const uint32_t now = TIM2->CNT;

	// checks for timeout or exit
	if ((now - mode_activity_ms) >= ADMIN_IDLE_TIMEOUT_MS)
	{
		show_result("Admin timed out", "");
		return;
	}
	if (key == '\0') // no key pressed
	{
		return;
	}
	if (key == '*') // exit pressed
	{
		show_result("Admin exited", "");
		return;
	}

	// update timeout timer
	mode_activity_ms = now;

	// prompts admin for either delete or add login
	if (userMode == ADMIN_MENU)
	{
		if (key == '1') // write mode
		{
			userMode = ADMIN_WRITE;
			show_login_prompt();
		}
		else if (key == '2') // delete mode
		{
			userMode = ADMIN_DEL;
			selected_slot = find_user_slot(ADMIN_SLOT, true);
			login_display_delete_prompt(selected_slot, false);
		}
	}
	// prompts admin for which login to delete
	else if (userMode == ADMIN_DEL)
	{
		if (selected_slot == LOGIN_NO_SLOT) // empty slot
		{
			return;
		}
		if ((key == '2') || (key == '8')) // scroll logins
		{
			selected_slot = find_user_slot(selected_slot, key == '8');
			login_display_delete_prompt(selected_slot, false);
		}
		else if (key == '#') //select login
		{
			userMode = ADMIN_DEL_CONFIRM;
			login_display_delete_prompt(selected_slot, true);
		}
	}
	// implies that usermode is ADMIN_DEL_CONFIRM and checks for confirm key
	else if (key == '#') // select key pressed
	{
		if (delete_login(selected_slot)) // successful delete
		{
			char detail[] = "Slot 00";
			login_display_slot_digits(&detail[sizeof "Slot " - 1U], selected_slot);
			show_result("User deleted", detail);
		}
		else // failed to find occupied login slot (undefined behavior check)
		{
			show_result("Slot unavailable", "");
		}
	}
}

/* Checks a login attempt for validity,
 * 	shows result on LCD and/or CH9328,
 * 	and changes mode for admin auth.
 */
static void submit_login(void)
{
	// initialization of admin login credentials
	if (userMode == ADMIN_SETUP)
	{
		const login_status_t status = provision_admin_login(&currLogin);
		if (status == LOGIN_OK) // successful admin login set!
		{
			show_result("Admin saved", "Slot 00");
		}
		else // admin login is not a valid login. failure
		{
			show_result("Setup failed", login_display_error_text(status));
		}
		return;
	}

	// generate report on login attempt
	const login_report_t currReport = (userMode == ADMIN_WRITE)
	                                ? write_login(&currLogin)
	                                : check_login(&currLogin);

	// show result of failed login attempt
	if (currReport.status != LOGIN_OK)
	{
		const char *title = "Login failed";
		if (userMode == ADMIN_WRITE) // failed adding new login
		{
			title = "Add failed";
		}
		else if (userMode == ADMIN_AUTH) // failed admin authentification
		{
			title = "Admin auth fail";
		}
		// show result of failed login attempt on LCD
		show_result(title, login_display_error_text(currReport.status));
		return;
	}

	// successful admin authentification
	if (userMode == ADMIN_AUTH)
	{
		if (currReport.slot == ADMIN_SLOT) // change to admin menu
		{
			reset_attempt();
			userMode = ADMIN_MENU;
			login_display_screen("Admin menu *Exit", "1 Add  2 Delete");
			mode_activity_ms = TIM2->CNT;
		}
		else // valid login as user, NOT admin
		{
			show_result("Admin required", "Use admin card");
		}
		return;
	}

	// successful user login or added user login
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

/* Returns true if timeout has occurred
 * Returns false if login activity detected
 * If true, it will reset login in show_result
 */
static bool expire_attempt(void)
{
	const bool card_ready = (currLogin.card_id[0] != '\0');
	const uint32_t now = TIM2->CNT;

	// check for full login entered
	if ((pin_digits_entered == PIN_LENGTH) && card_ready)
	{
		return false;
	}
	// check for user timeout
	if ((pin_digits_entered != 0U) || card_ready)
	{
		if ((now - attempt_started_ms) < LOGIN_ATTEMPT_TIMEOUT_MS)
		{
			return false;
		}
	}
	// check for admin idle timeout
	else if ((userMode == USER_READ) || (userMode == ADMIN_SETUP) ||
	         ((now - mode_activity_ms) < ADMIN_IDLE_TIMEOUT_MS))
	{
		return false;
	}

	show_result("Timed out", "Try again");
	return true;
}

/* Menus for requiring login input
 * 1. anyone logging in normally
 * 2. admin authenticating into admin menu
 */
static void poll_login_inputs(void)
{
	// checks if completed pin is still in 0.5s display hold
	const bool was_holding_pin = pin_hold_active;
	// flag to change display upon completing RFID or PIN
	bool display_changed = false;

	// timeout exits poll login attempt to reset login
	if (expire_attempt())
	{
		return;
	}

	// checks for input activity from keypad
	if (pin_digits_entered < PIN_LENGTH)
	{
		// get keypad input
		const char key = keypad_poll();
		// check for timeout after keypad poll
		if (expire_attempt())
		{
			return;
		}
		// check for blank login attempt
		const bool empty = (pin_digits_entered == 0U) && (currLogin.card_id[0] == '\0');
		// exits if exit key pressed
		if ((key == '*') && ((userMode != USER_READ) || !empty))
		{
			show_result("Cancelled", "");
			return;
		}
		// enters admin authentification if admin mode chosen
		if ((key == '#') && (userMode == USER_READ) && empty)
		{
			userMode = ADMIN_AUTH;
			mode_activity_ms = TIM2->CNT;
			show_login_prompt();
			return;
		}
		// checks for digit input for PIN
		if ((key >= '0') && (key <= '9'))
		{
			// starts timeout clock recording start time
			const uint32_t now = TIM2->CNT;
			if (empty)
			{
				attempt_started_ms = now;
			}
			// append digit input to current PIN
			currLogin.full_pin[pin_digits_entered] = key;
			++pin_digits_entered;
			currLogin.full_pin[pin_digits_entered] = '\0';
			// starts PIN hold when PIN completed
			if (pin_digits_entered == PIN_LENGTH)
			{
				pin_hold_active = true;
			}
			// flag to show PIN digit added
			display_changed = true;
		}
	}

	// checks for card input
	if (currLogin.card_id[0] == '\0')
	{
		// poll RFID reader for scan
		const status_t status = poll_rfid();
		// checks for timeout after RFID poll
		if (expire_attempt())
		{
			return;
		}
		// parse successful scan
		if (status == MI_OK)
		{
			// restart timeout timer
			if (pin_digits_entered == 0U)
			{
				attempt_started_ms = TIM2->CNT;
			}
			// get scan RFID in currLogin
			get_array_hex(rfid_exchange_buffer, currLogin.card_id, CARD_ID_LEN);
			// flag to show RFID completed
			display_changed = true;
		}
	}

	// checks if completed PIN display hold is finished
	if (was_holding_pin && ((TIM2->CNT - pin_completed_ms) >= PIN_COMPLETION_DELAY_MS))
	{
		pin_hold_active = false;
		// flag to stop showing completed PIN digits
		display_changed = true;
	}

	// submits a successful 2FA login
	if ((pin_digits_entered == PIN_LENGTH) && (currLogin.card_id[0] != '\0') && !pin_hold_active)
	{
		submit_login();
	}
	// changes display for login activity
	else if (display_changed)
	{
		// refresh LCD display with new input
		show_login_prompt();
		// progresses through 0.5s full PIN display hold
		if (pin_hold_active && !was_holding_pin)
		{
			pin_completed_ms = TIM2->CNT;
		}
	}
}

/* Check for RFID scan */
static status_t poll_rfid(void)
{
	// probe RFID for scan input
	status_t status = mfrc522_request(PICC_REQIDL, rfid_exchange_buffer);
	// parse card ID if request succeeds
	if (status == MI_OK)
	{
		status = mfrc522_anticoll(rfid_exchange_buffer);
	}
	return status;
}

/* Convert RFID raw array into char buffer */
static inline void get_array_hex(const uint8_t *array, char *buffer, size_t length)
{
	// hex lookup table
	static const char digits[] = "0123456789ABCDEF";

	// iterate through raw RFID array and convert to char
	for (size_t i = 0U; i < length; ++i)
	{
		const uint8_t byte = array[i];
		buffer[2U * i] = digits[byte >> 4U];
		buffer[(2U * i) + 1U] = digits[byte & 0x0FU];
	}

	// append string null character
	buffer[2U * length] = '\0';
}
