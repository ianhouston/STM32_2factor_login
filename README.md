# STM32 RFID and PIN Login

A bare-metal C project for the STM32 NUCLEO-F411RE. It combines an RFID card and a four-digit keypad PIN, shows prompts and results on a 16×2 LCD, and sends successful login messages to a USB host through a CH9328 keyboard bridge.

## Hardware and wiring

Pin names below are STM32 GPIO names. Connect the module grounds to the Nucleo ground.

| Peripheral | STM32 connections |
| --- | --- |
| MFRC522 RFID reader (SPI1) | `PA5` SCK, `PA6` MISO, `PA7` MOSI, `PC0` CS (labeled SDA on many modules), `PA8` RST, 3.3 V power |
| 16×2 LCD with PCF8574 backpack (I2C1) | `PB8` SCL, `PB9` SDA. The firmware uses address `0x27`. |
| 4×4 matrix keypad | Rows 1–4 on `PA0`, `PA1`, `PA4`, `PB0`. Columns 1–4 on `PC2`, `PC3`, `PC6`, `PC7`. |
| CH9328 serial-to-USB keyboard bridge | Connect `PA9` (USART1 TX, 9600 baud) to the CH9328 RX pin and connect the module's USB port to the host. |

## Build and flash

The repository contains the firmware source and headers. Use an STM32 project for the NUCLEO-F411RE to supply the CMSIS headers, startup code, and flash linker script. [STM32CubeIDE setup guide](https://www.st.com/content/st_com/en/stm32-mcu-developer-zone/start-a-project-with-an-mcu.html) · [STM32CubeF4 package](https://github.com/STMicroelectronics/STM32CubeF4)

1. Create or open a NUCLEO-F411RE project in STM32CubeIDE.
2. Copy the contents of [Src](Src/) and [Inc](Inc/) into the project's source and include directories. Replace generated files with the same names, including `main.c`.
3. Build with the `STM32F411xE` device define and the default 16 MHz HSI clock with AHB and APB prescalers set to 1. Flash over the board's ST-LINK USB connection.

## Use

1. At **Set admin slot 0**, enter a four-digit PIN and tap the admin card in either order.
2. Press `#` from the idle login screen and enter the admin credentials to open the admin menu.
3. Press `1` to add a user. Remove the admin card before choosing **Add**, then enter the new PIN and tap the new card.
4. Press `2` in the admin menu to delete a user. Use `2` and `8` to scroll occupied slots, `#` to select and confirm, and `*` to exit.
5. For a normal login, enter an enrolled PIN and tap its matching card in either order. The CH9328 types a message such as `User 1 logged in` on success.

The table holds one admin and up to 15 users. Entries created on the device are stored in RAM, so a reset clears them and prompts for admin setup again. A valid admin record preconfigured in [login_store.c](Src/login_store.c) skips the setup prompt.

## Code layout

- [main.c](Src/main.c) manages input polling, timeouts, and login modes.
- [login_store.c](Src/login_store.c) validates and manages the login table.
- [login_display.c](Src/login_display.c) renders the LCD prompts and menus.
- [Src](Src/) and [Inc](Inc/) also contain the peripheral drivers and their headers.

## License

[MIT](LICENSE)
