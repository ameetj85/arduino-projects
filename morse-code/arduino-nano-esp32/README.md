# ESP32 Morse Code Transmitter / Receiver

Two identical nodes, each built from an **Arduino Nano ESP32**, a **GME12864-13** 0.96" 128x64 I2C OLED, an LED, a passive buzzer and a push button. Flash the same sketch to both. Each node can key Morse with the button or take typed text over USB serial, show the message on its OLED and send it to the other node over ESP-NOW. The receiving node shows the message and plays it as Morse on its LED and buzzer.

- Schematic: [schematic.svg](schematic.svg)
- Wiring diagram: [wiring.svg](wiring.svg)
- Firmware: [morse_node/morse_node.ino](morse_node/morse_node.ino)

![schematic](schematic.svg)
![wiring](wiring.svg)

## Parts (per node, so buy two of each)
| Qty | Part |
|---|---|
| 1 | Arduino Nano ESP32 (ABX00083) + USB-C cable |
| 1 | GME12864-13 0.96" 128x64 I2C OLED (SSD1306) |
| 1 | Red LED + 330 ohm resistor |
| 1 | Passive buzzer (3-5 V) |
| 1 | 2N3904 NPN transistor, 1k ohm resistor, 1N4148 diode |
| 1 | Tactile push button |
| 1 | Breadboard + jumper wires |

## Pin map
| Function | Nano ESP32 pin | GPIO |
|---|---|---|
| OLED SDA | A4 | 11 |
| OLED SCL | A5 | 12 |
| OLED VCC / GND | 3V3 / GND | |
| Button (to GND) | D2 | 5 |
| LED (via 330 ohm) | D3 | 6 |
| Buzzer driver (via 1k to 2N3904 base) | D4 | 7 |

All pins are 3.3 V only and are not 5 V tolerant. Check the pin names against the silkscreen on your board, and the OLED pin order against the labels on the module. Orders differ between modules.

## Build and flash
```powershell
C:\Users\Ameet\arduino-cli\arduino-cli.exe core install arduino:esp32
C:\Users\Ameet\arduino-cli\arduino-cli.exe lib install "Adafruit SSD1306" "Adafruit GFX Library"
C:\Users\Ameet\arduino-cli\arduino-cli.exe compile --fqbn arduino:esp32:nano_nora C:\Temp\morse-code\morse_node
C:\Users\Ameet\arduino-cli\arduino-cli.exe upload -p COM5 --fqbn arduino:esp32:nano_nora C:\Temp\morse-code\morse_node
```
Replace `COM5` with each board's port (`arduino-cli board list`), and upload to both boards. If the OLED stays blank, run an I2C scanner. The sketch assumes address `0x3C`, so change `OLED_ADDR` if yours reports `0x3D`.

## Using it
- **Serial:** open a serial monitor at 115200 baud on either board, type a message and press Enter. It appears on that board's OLED (`>`), plays as sidetone, and shows on the other board (`<`) with Morse on its LED and buzzer.
- **Button:** short press = dit, press of 240 ms or more = dah. Pause 3 units for a new letter and 7 units for a space. After 3 s of silence the decoded message is sent. Hold the button 1 s or more to delete the last character. The bottom OLED line shows what you have keyed so far. The button is ignored while a message is playing.
- Timing is `UNIT_MS` (120 ms, about 10 WPM) at the top of the sketch.

## Notes
- ESP-NOW broadcast has no acknowledgement. If a message is lost (nodes too far apart), just send it again.
- Compiled with `arduino-cli` 1.6.0 and the Arduino ESP32 Boards core 2.0.18. It has not been run on hardware, so the hardware-dependent parts (OLED address, pin names) are the things to check first.
