# Circular analog watch

An ESP32 draws an analog watch on a round GC9A01 display, with the time kept by
a battery-backed DS3231 clock module. The face has black hour numerals, a red
13-24 inner ring, hour, minute and second hands, and the abbreviated weekday and
day of the month (such as Wed 14) in a small window at 3 o'clock. No Wi-Fi is needed.

![Watch face](preview.png)

*The watch face, rendered on a PC from the sketch's own drawing code.*

## Parts

- **ESP32-WROOM-32D** development board and a USB data cable. The wiring diagram
  shows the 30-pin DevKit layout.
- **HiLetgo GC9A01** 1.28" round display, 240 x 240, 3.3 V, 4-wire SPI.
- **DS3231** RTC module with its backup coin cell fitted.
- Breadboard and jumper wires. The power rails split the ESP32's 3V3 and GND
  between the two modules.

## Wiring

Unplug USB before wiring. Pin order varies between boards, so connect by
**label**, not position.

![Wiring diagram](wiring.svg)

| ESP32 pin | Connects to | Purpose |
|---|---|---|
| 3V3 | VCC on both modules | Power |
| GND | GND on both modules | Ground |
| GPIO22 (D22) | DS3231 SCL | I2C clock |
| GPIO21 (D21) | DS3231 SDA | I2C data |
| GPIO18 (D18) | Display SCL | SPI clock |
| GPIO23 (D23) | Display SDA | SPI data (MOSI) |
| GPIO17 (TX2) | Display DC | Data / command |
| GPIO5 (D5) | Display CS | Chip select |
| GPIO16 (RX2) | Display RST | Reset |

- **The display's SCL and SDA pins are SPI**, despite their names. Do not join
  them to the DS3231's SCL and SDA.
- **Power both modules from 3V3, not VIN or 5V.** DS3231 boards usually pull
  SDA and SCL up to VCC, and ESP32 pins are not 5 V tolerant.
- If your display has a **BL** or **BLK** (backlight) pin, connect it to 3V3.
- Leave the DS3231's 32K and SQW pins unconnected.

## Install

1. In the Arduino IDE, add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to
   **Preferences > Additional Boards Manager URLs**, then install **esp32 by
   Espressif Systems** (3.x) in Boards Manager.
2. In Library Manager, install **Adafruit GC9A01A** and **RTClib** (by
   Adafruit). Accept the prompt to install their dependencies, Adafruit GFX
   Library and Adafruit BusIO.
3. Open `circular-watch.ino`. Keep `watch_face.h` in the same folder.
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
is applied automatically from `TIME_ZONE`. If the module was previously set to
local time by another project, send `SET` once to correct it.

The sketch prints the local date and time to the Serial Monitor every five
seconds, for example `2026-12-16 14:30:00 EST`. Change `PRINT_INTERVAL` near the
top of the sketch to adjust how often.

## Customize

| To change | Edit |
|---|---|
| Time zone, pins, SPI speed, screen rotation | Constants at the top of `circular-watch.ino` |
| Colors, weekday names and the text on the dial | The "Appearance" section of `watch_face.h` |
| Hand length and thickness | `drawHands()` in `watch_face.h` |
| Numerals, tick marks and weekday/date window | `drawDial()` in `watch_face.h` |

## How it works

The sketch checks the DS3231 every 50 ms and redraws when the second changes. A
full-screen buffer needs 115 KB in one block, which an ESP32 without PSRAM often
cannot provide, so the face is drawn in four 240 x 60 strips that share one
29 KB buffer. Each strip is finished in memory before it is sent, which prevents
flicker.

## Troubleshooting

- **Blank display, backlight on:** check SCL, SDA, CS, DC and RST against the
  table. CS and DC are easy to swap.
- **Display completely dark:** check VCC and GND, and BL/BLK if it has one.
- **Corrupt or speckled picture:** shorten the jumper wires, or lower
  `TFT_SPI_HZ` to `10000000`.
- **Dark bands or stripes that never move:** if they stay in the same places
  whatever is on the screen, including a solid color, the display panel is
  probably faulty. Changing the sketch or SPI speed will not fix it.
- **"NO RTC" on the dial:** the DS3231 is not answering, or holds an invalid
  date. Check its power, SDA (GPIO21) and SCL (GPIO22). The sketch retries every
  second. If the Serial Monitor says the module was found, send `SET`.
- **Time resets after unplugging:** replace the DS3231's coin cell.
- **Time is off by whole hours:** check `TIME_ZONE`, then send `SET` again.
- **Upload fails:** check the port and use a data-capable USB cable. Some boards
  need the BOOT button held while uploading starts.
