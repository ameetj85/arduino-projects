# Touchscreen version

For the 2.8" 240x320 SPI TFT with an **ILI9341** display driver and **XPT2046** resistive touch. The screen replaces the OLED. The button, LED and buzzer circuit are unchanged.

| Board | Sketch |
|---|---|
| Arduino Nano ESP32 | [morse_touch_nano/morse_touch_nano.ino](morse_touch_nano/morse_touch_nano.ino) |
| ESP-WROOM-32 30-pin | [esp32-wroom/morse_touch_esp32/morse_touch_esp32.ino](esp32-wroom/morse_touch_esp32/morse_touch_esp32.ino) |

The ESP-NOW message format is the same, so touchscreen and OLED nodes can talk to each other.

## Wiring
Nano ESP32 breadboard diagram: [morse_touch_nano/wiring-breadboard.svg](morse_touch_nano/wiring-breadboard.svg)

Remove the four OLED wires first.

| Screen pin | Nano ESP32 | ESP32 DevKit |
|---|---|---|
| VCC | 3V3 | 3V3 |
| GND | GND | GND |
| CS | D10 | TX2 (GPIO17) |
| RESET | D8 | D4 (GPIO4) |
| DC (or RS) | D9 | RX2 (GPIO16) |
| SDI (MOSI) | D11 | D23 |
| SCK | D13 | D18 |
| LED (backlight) | 3V3 | 3V3 |
| SDO (MISO) | not connected | not connected |
| T_CLK | D13 | D18 |
| T_CS | D7 | D21 |
| T_DIN | D11 | D23 |
| T_DO | D12 | D19 |
| T_IRQ | not connected | not connected |

- SCK and T_CLK share one board pin, as do SDI and T_DIN. Use a breadboard column to split each.
- Leave the screen's SDO unconnected. The sketch never reads from the display, and on some modules SDO interferes with the touch signal.
- Check your module's documentation for the VCC and backlight voltage. Never connect a 5 V signal to a board pin.
- The SD card pins are not used.

## Libraries
In the Arduino IDE (**Tools > Manage Libraries**), install:
- **Adafruit ILI9341** (choose "Install all" for its dependencies)
- **Adafruit GFX Library**
- **XPT2046_Touchscreen** by Paul Stoffregen

Board setup is the same as for the OLED versions.

## First boot: calibration
The screen shows a cross three times: top-left, top-right, bottom-left. Touch each one with the stylus. The result is saved on the board.

To redo it, hold the Morse button while powering up, or type `/cal` in the Serial Monitor. If nothing is touched for 30 seconds, calibration is skipped.

## Using it
- Type on the on-screen keyboard and press **SEND**. The message is sent to the other node, shown as text and as dots and dashes, and played on the LED and buzzer. Played elements turn green.
- **SYM** switches to punctuation, **DEL** deletes one character.
- Incoming messages appear after `<` in blue.
- The button and Serial Monitor work as before. If you tap the screen while a button-keyed message is waiting, it is no longer sent automatically: press SEND.

## If something is wrong
| Symptom | Check |
|---|---|
| White or blank screen | VCC, backlight, CS, DC, RESET, SCK and SDI wiring |
| Picture upside down | Change `SCREEN_ROTATION` from 1 to 3, then run `/cal` |
| Touch does nothing | T_CS, T_DO, T_CLK and T_DIN wiring |
| Wrong key registers | Run `/cal` again |
