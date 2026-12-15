# ESP32 Morse Code Transmitter / Receiver (ESP-WROOM-32, 30-pin DevKit)

Two identical nodes, each built from an **ESP-WROOM-32 30-pin DevKit** (DOIT ESP32 DevKit V1 style), a **GME12864-13** 0.96" 128x64 I2C OLED, an LED, a buzzer and a push button. Flash the same sketch to both. Each node can key Morse with the button or take typed text over USB serial, show the message on its OLED and send it to the other node over ESP-NOW. The receiving node shows the message and plays it as Morse on its LED and buzzer.

This is a port of the Nano ESP32 version in the parent folder. That version is unchanged.

- Schematic: [schematic.svg](schematic.svg)
- Breadboard wiring: [wiring-breadboard.svg](wiring-breadboard.svg)
- Firmware: [morse_node/morse_node.ino](morse_node/morse_node.ino)

![breadboard](wiring-breadboard.svg)

## Parts (per node, so buy two of each)
| Qty | Part |
|---|---|
| 1 | ESP-WROOM-32 30-pin DevKit + USB cable (micro-USB or USB-C, depending on the board) |
| 1 | GME12864-13 0.96" 128x64 I2C OLED (SSD1306) |
| 1 | Red LED + 330 ohm resistor |
| 1 | Passive buzzer (3-5 V) |
| 1 | 2N3904 NPN transistor, 1k ohm resistor, 1N4148 diode |
| 1 | Tactile push button |
| 1 | Full-size breadboard + jumper wires |

## Pin map
| Function | Board pin | GPIO |
|---|---|---|
| OLED SDA | D21 | 21 |
| OLED SCL | D22 | 22 |
| OLED VCC / GND | 3V3 / GND | |
| Button (to GND) | D25 | 25 |
| LED (via 330 ohm) | D26 | 26 |
| Buzzer driver (via 1k to 2N3904 base) | D27 | 27 |

Why these pins: 21 and 22 are the ESP32's default I2C pins. 25, 26 and 27 are ordinary GPIOs that are not boot-strapping pins (avoid GPIO 0, 2, 5, 12, 15) and have internal pull-ups (GPIO 34-39 do not). All pins are 3.3 V only. The sketch uses GPIO numbers, so it does not depend on how your board labels the pins. Check the pin names against the silkscreen on your board, and the OLED pin order against the labels on the module, because orders differ between modules.

## Breadboard note
The pin rows of this DevKit are 0.9 in apart, so on a full-size breadboard it sits in rows b and i and leaves rows a and j free for jumpers. Some 30-pin boards are 1.0 in apart. Those leave no free hole on one side, so use two breadboards side by side. Your board's silkscreen order may also differ from the diagram: always wire by pin name.

## Build and flash
This version needs the Espressif core (`esp32:esp32`), not the Arduino Nano ESP32 core.
```powershell
C:\Users\Ameet\arduino-cli\arduino-cli.exe config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
C:\Users\Ameet\arduino-cli\arduino-cli.exe core update-index
C:\Users\Ameet\arduino-cli\arduino-cli.exe core install esp32:esp32
C:\Users\Ameet\arduino-cli\arduino-cli.exe lib install "Adafruit SSD1306" "Adafruit GFX Library"
C:\Users\Ameet\arduino-cli\arduino-cli.exe compile --fqbn esp32:esp32:esp32doit-devkit-v1 C:\Temp\morse-code\esp32-wroom\morse_node
C:\Users\Ameet\arduino-cli\arduino-cli.exe upload -p COM5 --fqbn esp32:esp32:esp32doit-devkit-v1 C:\Temp\morse-code\esp32-wroom\morse_node
```
Replace `COM5` with each board's port (`arduino-cli board list`) and upload to both boards. Many of these boards need you to hold the **BOOT** button while the upload starts ("Connecting..."). If the OLED stays blank, run an I2C scanner: the sketch assumes address `0x3C`, so change `OLED_ADDR` if yours reports `0x3D`. Some DevKits need a USB-serial driver (CP2102 or CH340) installed on Windows.

## Using it
- **Serial:** open a serial monitor at 115200 baud on either board, type a message and press Enter. It appears on that board's OLED (`>`), plays as sidetone, and shows on the other board (`<`) with Morse on its LED and buzzer.
- **Button:** short press = dit, press of 240 ms or more = dah. Pause 3 units for a new letter and 7 units for a space. After 3 s of silence the decoded message is sent. Hold the button 1 s or more to delete the last character. The button is ignored while a message is playing.
- Timing is `UNIT_MS` (120 ms, about 10 WPM) at the top of the sketch.

## Notes
- ESP-NOW broadcast has no acknowledgement. If a message is lost (nodes too far apart), just send it again.
- The sketch code is otherwise the same as the Nano ESP32 version: only the pin numbers and the `Wire.begin(SDA, SCL)` call changed.
- Not yet built for this board or run on hardware. The sketch was only syntax-checked by compiling it with the installed Arduino Nano ESP32 core, because the Espressif core is not installed here. The hardware-dependent parts (OLED address, pin names, board option) are the things to check first.
