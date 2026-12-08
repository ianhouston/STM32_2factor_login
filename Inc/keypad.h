/*
 * keypad.h
 *
 *  Created on: Nov 27, 2026
 *      Author: ianhouston
 */

#ifndef KEYPAD_H_
#define KEYPAD_H_

void keypad_init(void);

/* Call repeatedly after keypad_init(). Each scan uses delay() for about 4 ms.
 * Returns a key once per debounced press, or '\0' if there is no new press.
 */
char keypad_poll(void);

#endif /* KEYPAD_H_ */
