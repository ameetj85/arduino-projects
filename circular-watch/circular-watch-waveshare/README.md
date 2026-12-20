# Circular analog watch: Waveshare LCD version

An ESP32 draws an analog watch on the round **Waveshare 1.28inch LCD Module**,
with the time kept by a battery-backed DS3231 clock module. The face has black
hour numerals, a red 13-24 inner ring, hour, minute and second hands, and the
abbreviated weekday and day of the month (such as Wed 14) at 3 o'clock. No Wi-Fi
is needed.

This is a variant of the [generic GC9A01 version](../README.md). The watch face
is the same. The display's pins are named differently, and this version adds a
backlight wire so the sketch can set the brightness.

![Watch face](preview.png)

*The watch face, rendered on a PC from the sketch's own drawing code.*

## Parts

- **ESP32-WROOM-32D** development board and a USB data cable. The wiring diagram
  shows the 30-pin DevKit layout.
- **Waveshare 1.28inch LCD Module**, 240 x 240, GC9A01 driver, with its 8-pin
  cable. This is the version without touch.
- **DS3231** RTC module with its backup coin cell fitted.
- Breadboard and jumper wires. If the display cable ends in sockets, use
  male-to-male jumpers to join it to the breadboard.

## Wiring

Unplug USB before wiring. Connect by the **labels printed on the boards**. Cable
wire colors may not match the drawing, so trace each wire from its label.

![Wiring diagram](wiring.svg)

| ESP32 pin | Connects to | Purpose |
|---|---|---|
| 3V3 | VCC on both modules | Power |
| GND | GND on both modules | Ground |
| GPIO22 (D22) | DS3231 SCL | I2C clock |
| GPIO21 (D21) | DS3231 SDA | I2C data |
| GPIO23 (D23) | Display DIN | SPI data (MOSI) |
| GPIO18 (D18) | Display CLK | SPI clock |
| GPIO5 (D5) | Display CS | Chip select |
| GPIO17 (TX2) | Display DC | Data / command |
| GPIO16 (RX2) | Display RST | Reset |
| GPIO4 (D4) | Display BL | Backlight brightness (PWM) |

- **Power both modules from 3V3, not VIN or 5V.** The display also accepts 5 V,
  but ESP32 signals are 3.3 V, and DS3231 boards usually pull SDA and SCL up to
  VCC, which ESP32 pins cannot tolerate at 5 V.
- Leave the DS3231's 32K and SQW pins unconnected.

**Changing over from the generic display?** Unplug USB, then move its SDA wire to
DIN and its SCL wire to CLK. CS, DC, RST, VCC and GND keep the same names. Add
one new wire from GPIO4 to BL.

## Install

1. In the Arduino IDE, add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to
   **Preferences > Additional Boards Manager URLs**, then install **esp32 by
   Espressif Systems** in Boards Manager. Version 3.x is required.
2. In Library Manager, install **Adafruit GC9A01A** and **RTClib** (by
   Adafruit). Accept the prompt to install their dependencies, Adafruit GFX
   Library and Adafruit BusIO.
3. Open `circular-watch-waveshare.ino`. Keep `watch_face.h` in the same folder.
4. Set `TIME_ZONE` near the top of the sketch if you are not in US Eastern time.
5. Select **ESP32 Dev Module** and your port, then upload.

Or with Arduino CLI, from this folder:

```text
arduino-cli lib install "Adafruit GC9A01A" RTClib
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload --fqbn esp32:esp32:esp32 --port YOUR_PORT .
```

## Set the time

If the DS3231 reports that it has lost power, as a new module normally does, the
sketch sets it to the time the sketch was compiled. That is usually slow by the
length of the upload.

To set it exactly, open the Serial Monitor at **115200 baud** with the line
ending set to **Newline**, and send the local time in 24-hour format:

```text
SET 2026-12-16 14:30:00
```

The DS3231 stores UTC, and the sketch converts it to local time. Daylight saving
is applied automatically from `TIME_ZONE`.

The sketch prints the local date and time to the Serial Monitor every five
seconds, for example `2026-12-16 14:30:00 EST`. Change `PRINT_INTERVAL` near the
top of the sketch to adjust how often.

## Customize

| To change | Edit |
|---|---|
| Backlight brightness, 0 to 100 percent | `BRIGHTNESS` in `circular-watch-waveshare.ino` |
| Time zone, pins, SPI speed, screen rotation | Constants at the top of `circular-watch-waveshare.ino` |
| Colors, weekday names and the text on the dial | The "Appearance" section of `watch_face.h` |
| Hand length and thickness | `drawHands()` in `watch_face.h` |
| Numerals, tick marks and weekday/date window | `drawDial()` in `watch_face.h` |

`watch_face.h` is a copy of the one in the generic version, so changes to one do
not affect the other.

## How it works

The sketch checks the DS3231 every 50 ms and redraws when the second changes. The
face is drawn in four 240 x 60 strips that share one 29 KB buffer, because a
full-screen buffer may not fit in one block of ESP32 memory. Each strip is
finished in memory before it is sent, which prevents flicker. The backlight stays
off until the first face has been drawn.

## Troubleshooting

- **Display completely dark:** check BL (GPIO4), VCC and GND, that the cable plug
  is fully seated, and that `BRIGHTNESS` is above 0. To test the backlight alone,
  unplug USB, move BL from GPIO4 to 3V3, and plug in again.
- **Blank display, backlight on:** check DIN, CLK, CS, DC and RST against the
  table. CS and DC are easy to swap.
- **Corrupt or speckled picture:** shorten the wires, or lower `TFT_SPI_HZ` to
  `10000000`.
- **Dark bands or stripes that never move:** if they stay in the same places
  whatever is on the screen, including a solid color, the display panel is
  probably faulty.
- **"NO RTC" on the dial:** the DS3231 is not answering, or holds an invalid
  date. Check its power, SDA (GPIO21) and SCL (GPIO22). The sketch retries every
  second. If the Serial Monitor says the module was found, send `SET`.
- **Time resets after unplugging:** replace the DS3231's coin cell.
- **Time is off by whole hours:** check `TIME_ZONE`, then send `SET` again.
- **Upload fails:** check the port and use a data-capable USB cable. Some boards
  need the BOOT button held while uploading starts.

Reference: [Waveshare 1.28inch LCD Module wiki](https://www.waveshare.com/wiki/1.28inch_LCD_Module).
