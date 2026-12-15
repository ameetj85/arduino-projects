# Nano Weather Clock

An Arduino Nano clock that shows the date, US Eastern time, temperature (°F) and relative humidity on a small OLED. A battery-backed DS3231 keeps time while the power is off, and EST/EDT switching is automatic.

```
Mon, Dec 14 2026        EST
---------------------------
        3:45:12 PM
---------------------------
72.5°F               45% RH
```

## Set or reset the time and date

### From the Serial Monitor (recommended)

No code change or re-upload is needed.

1. Connect the Nano by USB and open the Arduino IDE.
2. Select the Nano's port under **Tools > Port** (`COM14` on the original PC).
3. Open **Tools > Serial Monitor**. Set it to **9600 baud** and **Newline** line ending.
4. Opening the monitor normally restarts the Nano. Wait for this line:
   ```
   Send 'SET YYYY-MM-DD HH:MM:SS' (Eastern) to set the clock.
   ```
5. Type the current date and time, then press Enter:
   ```
   SET 2026-12-14 15:30:00
   ```
6. The Nano replies `RTC set.` and the display updates immediately.

Rules for the command:

- Use **US Eastern local time**, as a wall clock shows it. Don't convert to UTC or adjust for daylight saving; the sketch does both.
- Use 24-hour time: 3:30 PM is `15:30:00`.
- `SET` must be uppercase, and both date and time are required.
- For best accuracy, type a time a few seconds ahead and press Enter when it arrives.

With `arduino-cli`, open the same serial connection with:

```
arduino-cli monitor -p COM14 -c baudrate=9600
```

### From the computer's clock, by uploading

Use this if the Serial Monitor isn't an option. The PC must be set to Eastern time.

1. In `NanoWeatherClock.ino`, change `FORCE_SET_TIME` to `1` and upload. The clock is set to the time the sketch was compiled, so it runs roughly 10–20 seconds slow.
2. Change `FORCE_SET_TIME` back to `0` and **upload again**. If you skip this, the clock jumps back to the old compile time at every restart.

### What happens automatically

| Event | Effect on the time |
|---|---|
| Daylight saving starts or ends | Adjusts itself |
| Nano unplugged, RTC battery good | Time is kept |
| Sketch re-uploaded, RTC battery good | Time is kept |
| RTC loses all power (new module, or dead/missing battery while unplugged) | At the next start, set to the sketch's **compile time** |

In the last case, the compile time may be days or months old. If the clock shows an old date after being unplugged, replace the RTC battery and send a `SET` command.

## Hardware

- Arduino Nano (ATmega328P, 5 V); this one is a clone with a CH340 USB chip
- DHT11 temperature/humidity sensor, 3-pin module
- DS3231 real-time clock module (ZS-042) with backup cell
- GME12864 1.3" 128×64 I²C OLED
- Breadboard, jumper wires and a USB cable

### Wiring

See [wiring_diagram.svg](wiring_diagram.svg) for the full breadboard layout.

| Module | Module pin | Nano pin |
|---|---|---|
| DHT11 | S (signal) | D2 |
| DS3231 | SDA | A4 |
| DS3231 | SCL | A5 |
| OLED | SDA | A4 |
| OLED | SCL | A5 |
| All three | VCC / + | 5V |
| All three | GND / − | GND |

The OLED (address 0x3C) and DS3231 (0x68) share the I²C bus. No extra resistors are needed.

> **Check the printed pin labels.** Pin order varies between OLED and DHT11 modules, and swapping VCC and GND can destroy the display.

> **RTC battery:** the ZS-042 module charges its cell. Use a rechargeable LIR2032, or remove the charging diode or 200 Ω resistor before using a regular CR2032.

## Build and upload

1. Install the WCH CH340/CH341 driver if the Nano doesn't appear as a COM port.
2. Install these from the Arduino Library Manager:
   - **U8g2** by olikraus
   - **RTClib** by Adafruit (plus Adafruit BusIO)
   - **DHT sensor library** by Adafruit (plus Adafruit Unified Sensor)
3. Open `NanoWeatherClock/NanoWeatherClock.ino`.
4. Under **Tools**, select Board **Arduino Nano**, Processor **ATmega328P** and the Nano's port.
5. Click **Upload**.

Or, from the project folder with `arduino-cli`:

```
arduino-cli compile NanoWeatherClock
arduino-cli upload NanoWeatherClock
```

The board and port defaults are in `NanoWeatherClock/sketch.yaml`. Change `default_port` there, or add `-p COMx`, if your port isn't `COM14`.

## Settings

These are near the top of `NanoWeatherClock.ino`. Upload again after changing one.

| Setting | Default | Purpose |
|---|---|---|
| `DHT_PIN` | `2` | Pin connected to the DHT11 signal |
| `DHT_TYPE` | `DHT11` | Sensor model |
| `USE_DST` | `1` | `1` = automatic EST/EDT, `0` = always EST |
| `FORCE_SET_TIME` | `0` | `1` = set the clock from compile time at every start |
| `DEBUG_SERIAL` | `0` | `1` = print UTC time and readings every time the screen redraws |
| `OLED_SH1106` | `0` | `1` = SH1106 display controller, `0` = SSD1306/SSD1315 |
| `EST_OFFSET_SEC` | −5 hours | Standard-time offset from UTC |
| `DHT_INTERVAL_MS` | `2000` | Time between sensor reads; keep at 1000 or more |
| `DHT_MAX_FAILS` | `3` | Consecutive failed reads before dashes are shown |

For another time zone, changing `EST_OFFSET_SEC` is not enough: the daylight-saving changeover hours in `isEasternDst()` and the `EST`/`EDT` labels in `drawScreen()` are also specific to Eastern time.

## How it works

- The DS3231 stores **UTC**. The sketch converts to Eastern time for display, and `SET` converts the other way.
- Daylight saving follows current US rules: second Sunday in March to first Sunday in November, at 2:00 AM.
- The main loop checks for serial commands, reads the DHT11 every 2 seconds, and polls the RTC 10 times a second, redrawing when the second changes or a new reading is due.
- The display is drawn in small pages, which keeps memory use within the Nano's 2 KB of RAM.

## Troubleshooting

| Symptom | What to try |
|---|---|
| Wrong time or date | Send a `SET` command. If it happens again after unplugging, check the RTC battery. |
| Time goes back to the same old value at every restart | Set `FORCE_SET_TIME` to `0` and upload again. |
| `SET` gets no reply | Check for 9600 baud and Newline line ending, and wait for the startup message before typing. |
| `SET` replies with `Usage: ...` | Check the format: `SET YYYY-MM-DD HH:MM:SS`, uppercase `SET`. |
| `RTC not found!` on screen | Check DS3231 power, SDA to A4 and SCL to A5, then restart the Nano. |
| Screen blank or showing noise | Check the wiring, then try `OLED_SH1106` set to `1`. |
| `--.-` and `--%`, or `DHT11 read failed` in the monitor | Check DHT11 power and signal to D2. Dashes are normal for the first couple of seconds. |
| Upload fails with `stk500_getsync(): not in sync` | Select Processor **ATmega328P (Old Bootloader)**. |
| Upload fails because the port is busy | Close any open Serial Monitor. |

## Files

| File | Contents |
|---|---|
| `NanoWeatherClock/NanoWeatherClock.ino` | The sketch |
| `NanoWeatherClock/sketch.yaml` | `arduino-cli` board and port defaults |
| `wiring_diagram.svg` | Breadboard wiring, parts and notes |
