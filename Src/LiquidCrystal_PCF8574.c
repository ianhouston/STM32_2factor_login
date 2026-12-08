#include "LiquidCrystal_PCF8574.h"
#include "stdint.h"
#include "i2c.h"
extern void delay(int ms);
#define SLAVE_ADDRESS_LCD (0x27) // Slave address for this I2C adaptor


/*Each byte in data_t combines two separate pieces of
 * information into a single 8-bit packet */

/*Upper 4 bits (D7–D4): Come from data_u or data_l
 * (where the lower 4 bits are 0000).*/

/*• Lower 4 bits (Backlight, EN, RW, RS): Come from the hex
 * mask 0x0C or 0x08 (where the upper 4 bits are 0000).
 * */
void lcd_send_cmd (char cmd)
{
	/*Splits the 8-Bit Character into Two 4-Bit Halves*/
  char data_u, data_l;
	uint8_t data_t[4];
	/* isolates the upper 4 bits*/
	data_u = (cmd&0xf0);
	/*shifts the lower 4 bits up into the top half of the byte */
	data_l = ((cmd<<4)&0xf0);
	/*Setting RS = 1 tells the LCD that the incoming bits
	 * are character data to display, not a system command.*/
	/*Builds the 4-Byte Transmission Packet*/
	/*The function packs both 4-bit halves—along
	 * with their EN High-to-Low pulses—into a 4-byte array:*/
	/* Places the upper 4 bits of your command onto D7–D4 and
	 * sets EN = 1. This prepares the data on the pins before latching.*/
	data_t[0] = data_u|0x0C;  //EN=1, RS (Register Select Pin) =0
	/*• Keeps the exact same upper 4 bits on D7–D4 while dropping EN = 0.
	 * This 1 → 0 transition signals the LCD to read and store the upper
	 * half of the command.*/
	data_t[1] = data_u|0x08;  //EN=0, RS =0
	/*• Replaces the data pins with the lower 4 bits of your command
	 * and raises EN = 1 again to prepare the second half.*/
	data_t[2] = data_l|0x0C;  //EN=1, RS=0
	/*Keeps the lower 4 bits on D7–D4 and drops EN = 0.
	 * This second 1 → 0 transition latches the lower half,
	 * allowing the LCD to combine both halves and execute the
	 * full 8-bit command.
	 * */
	data_t[3] = data_l|0x08;  //EN=0, RS=0
	lcd_write_i2c(SLAVE_ADDRESS_LCD,(uint8_t *)data_t,4);
}

void lcd_send_data (char data)
{
	char data_u, data_l;
	uint8_t data_t[4];
	data_u = (data&0xf0);
	data_l = ((data<<4)&0xf0);
	data_t[0] = data_u|0x0D;  //EN=1, RS=1
	data_t[1] = data_u|0x09;  //EN=0, RS=1
	data_t[2] = data_l|0x0D;  //EN=1, RS=1
	data_t[3] = data_l|0x09;  //EN=0, RS=1
	lcd_write_i2c(SLAVE_ADDRESS_LCD,(uint8_t *)data_t,4);
}

void setCursor(int a, int b)
{
	int i=0;
	switch(b){
	case 0:lcd_send_cmd(0x80);break;
	case 1:lcd_send_cmd(0xC0);break;
	case 2:lcd_send_cmd(0x94);break;
	case 3:lcd_send_cmd(0xd4);break;}
	for(i=0;i<a;i++)
	lcd_send_cmd(0x14);
}


void lcd_send_string (char *str)
{
	while (*str) lcd_send_data (*str++);
}
void lcd_init (void)
{
	/*According to the HD44780 data sheet, to reliably
	 * reset the LCD and switch it into 4-bit mode without
	 * relying on the internal power-on reset circuit,
	 * the STM32 MCU sends 0x03 three times in a row
	 * with specific delays:*/
	// 4-bit format selected for LCD display

	delay(41);  // wait for >40ms
	lcd_send_cmd (0x3);
	delay(5);  // wait for >4.1ms
	lcd_send_cmd (0x3);
	delay(1);  // wait for >100us
	lcd_send_cmd (0x3);
	delay(10); //wait for >9ms
	lcd_send_cmd (0x2);  // Set 4bit mode in the final step
	delay(10);

  // Display commands
  // Function set --> DL=0 (4 bit mode), N = 1 (2 line display)
  // F = 0 (5x8 characters)
	lcd_send_cmd (0x28);
	delay(1);
	//Display on/off control --> D=0,C=0, B=0  ---> display off
	lcd_send_cmd (0x08);
	delay(1);
	lcd_send_cmd (0x01);  // clear display
	delay(1);
	delay(1);
	//Entry mode set --> I/D = 1 (increment cursor) & S = 0 (no shift)
	lcd_send_cmd (0x06);
	delay(1);
	//Display on/off control --> D = 1, C and B = 0.
	//(Cursor and blink, last two bits)
	lcd_send_cmd (0x0C);

}

void lcd_clear (void)
{
	#define LCD_CLEARDISPLAY 0x01
	lcd_send_cmd(LCD_CLEARDISPLAY);
	delay(100);
}
