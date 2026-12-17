# Indoor weather station with outdoor conditions

An ESP32 measures **indoor temperature, relative humidity and pressure** using
a BME280, and fetches **outdoor temperature, humidity, wind and pressure** for a
configured location over Wi-Fi. An OLED displays both; the USB Serial Monitor
provides additional status. All hardware stays indoors. Outdoor values are
Open-Meteo's model-based current conditions, not measurements from a sensor
outside your home. This is not a forecast, data logger, air-quality monitor or
safety instrument.

## Parts

- **30-pin DOIT-style ESP32 DevKit V1**, based on the original ESP32, with a
  USB data cable and USB power. Check the pin labels: other ESP32 boards and
  some DevKit variants have different layouts.
- Six-pin **GY-BM ME/PM 280** breakout with a BME280 sensor (not BMP280),
  labeled VCC, GND, SCL, SDA, CSB and SDO, with soldered header pins.
- 128 x 64 pixel **SSD1306 I2C** OLED module with VCC, GND, SCL and SDA pins,
  specified by its manufacturer to work with **3.3 V power and 3.3 V I2C**.
  Do not use an SPI-only display.
- Full-size solderless breadboard with at least 50 numbered rows and power rails
  on both sides, plus 14 male-to-male jumper wires. Solder straight male
  headers to the modules. If the ESP32 blocks access to column J, use two
  15-pin, 2.54 mm-pitch stacking headers with long male legs to raise it above
  the breadboard; make sure the header bodies leave column J accessible.
- Internet access on a **2.4 GHz Wi-Fi** network.

The display and breakout pin order can vary: connect by **label**, not position.
The pictured purple breakout may contain either a BME280 or a BMP280: the
board label alone does not identify the chip. This sketch requires a BME280
for humidity. Power the sensor and OLED from **3.3 V**, never 5 V, and ensure
their I2C pull-ups go to 3.3 V; ESP32 GPIO pins are not 5 V tolerant.
Verify that the modules have I2C pull-ups; if neither does, add one 4.7 kΩ
resistor from SDA to 3V3 and another from SCL to 3V3.

## Wiring

Unplug USB before wiring or changing connections. The drawing shows a top view
of the components plugged into the breadboard; their bodies are illustrations,
not exact outlines. Use the specified 30-pin ESP32 layout and an OLED whose
header order is **GND, VCC, SCL, SDA** when oriented as shown. If your parts
have another pin order, use their actual labels and adjust the row connections
instead of copying these row numbers.

![Indoor weather station breadboard wiring](wiring.svg)

1. With its USB connector at the bottom, place the ESP32 across the center
   gap: its two pin rows occupy A5–A19 and I5–I19. Check that the right-hand
   pins at rows 6, 9, 18 and 19 are labeled D22, D21, GND and 3V3 respectively.
   Column J must be accessible for jumpers; if it is blocked, raise the board
   as described in Parts.
2. Rotate the pictured six-pin sensor so its header pins occupy E28–E33, in
   order VCC, GND, SCL, SDA, CSB, SDO. Its body extends to the right. The
   example uses different row numbers and orientation from the photograph;
   relocate the modules or adapt the jumpers to their actual connected rows.
3. Rotate the example OLED so its four header pins occupy E43–E46, in order
   GND, VCC, SCL, SDA, with its body extending to the right.
4. Insert the following jumpers. Rail positions are flexible within the same
   continuous rail segment:

| Color / signal | From | To |
|---|---|---|
| Red / 3V3 | J19 (ESP32 3V3 row) | right + rail |
| Red / 3V3 | right + rail | left + rail |
| Red / 3V3 | left + rail | A28 (BME VCC row) |
| Red / 3V3 | left + rail | A32 (BME CSB row) |
| Red / 3V3 | left + rail | A44 (OLED VCC row) |
| Blue / GND | J18 (ESP32 GND row) | right - rail |
| Blue / GND | right - rail | left - rail |
| Blue / GND | left - rail | A29 (BME GND row) |
| Blue / GND | left - rail | A33 (BME SDO row) |
| Blue / GND | left - rail | A43 (OLED GND row) |
| Orange / SCL | J6 (ESP32 D22 row) | C30 (BME SCL row) |
| Orange / SCL | D30 (BME SCL row) | C45 (OLED SCL row) |
| Green / SDA | J9 (ESP32 D21 row) | C31 (BME SDA row) |
| Green / SDA | D31 (BME SDA row) | C46 (OLED SDA row) |

Within each numbered row, holes A–E are connected together, and F–J are
connected together separately. The center gap isolates the two halves, and
different numbered rows are not connected. A jumper and a component pin must
occupy **different holes in the same connected half-row**, not the same hole.
Only the colored circular ends of a drawn wire connect; crossings do not.
Bridge any breaks in the power rails as well as connecting left rails to right
rails. Connect **CSB to 3V3** for I2C mode and **SDO to GND** for address
`0x76`, as shown. Confirm 3V3 and GND are not shorted and check module voltage
ratings and pin labels before powering up. No mains wiring is needed.

## Install and configure

1. Install the Arduino IDE. Add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to
   **Preferences > Additional Boards Manager URLs**. In Boards Manager install
   **esp32 by Espressif Systems**, version **3.3.12** or another compatible
   3.x release. Select **ESP32 Dev Module** and the connected board's port.
2. In Library Manager install **Adafruit BME280 Library**, **Adafruit Unified
   Sensor**, **Adafruit GFX Library**, **Adafruit SSD1306**, **Adafruit
   BusIO**, and **ArduinoJson 7**. Accept dependency installation prompts.
3. Copy `station-config.example.h` to `station-config.h` in the same folder as
   `weather-station.ino`. Set the Wi-Fi network name and password, and replace
   both `NAN` values with your latitude and longitude in decimal degrees.
   North/east are positive, south/west negative. Open-Meteo's
   [location search](https://open-meteo.com/en/docs) can help find coordinates.
   Without a valid configuration, indoor readings still work.
4. Open `weather-station.ino` and upload it. If the IDE moves it to a matching
   sketch folder, ensure `station-config.h` moves with it. Open **Tools >
   Serial Monitor** at **115200 baud**.

`station-config.h` is ignored by Git, but is stored locally and the credentials
are embedded in the device firmware. Do not share that file or a firmware
image containing your credentials. The weather request sends your coordinates
and IP address to Open-Meteo; time synchronization contacts NTP servers.
Review the provider's [terms](https://open-meteo.com/en/terms) for your use.

With Arduino CLI, the ESP32 core and the same libraries installed:

```text
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload --fqbn esp32:esp32:esp32 --port YOUR_PORT .
```

Replace `YOUR_PORT` with the actual port, such as `COM3`.

## How it works

GPIO21 and GPIO22 form a shared I2C bus. The BME280 library compensates the
sensor measurements using factory calibration. The sketch converts pressure
from pascals to hectopascals (hPa); this is **local station pressure**, not
sea-level-corrected pressure. Temperatures on the OLED and serial monitor are
shown in degrees Fahrenheit, and outdoor wind speed is shown in miles per hour
(mph).

The OLED alternates every eight seconds between an **indoor sensor** page and
an **outdoor model** page, with a large temperature reading on each. Indoor
humidity and station pressure appear below the temperature; outdoor humidity,
wind speed, surface pressure and the age in minutes since the last successful
fetch appear on the outdoor page. `1/2` and `2/2` identify the pages. Outdoor
pressure is the provider's model-based **surface pressure**, not a local
sensor measurement or a sea-level-corrected weather report; differences in
model elevation and conditions can make it differ from the indoor reading.
If the provider omits pressure, the outdoor page shows `Pressure: --` while
retaining the other available outdoor values.

Indoor readings are attempted at startup and every five seconds. The ESP32
connects to Wi-Fi, obtains network time for TLS certificate validation, then
requests current conditions from Open-Meteo via HTTPS. Successful requests
are repeated every 15 minutes; failed requests and Wi-Fi connections are
retried after one minute. The display shows the age since the last successful
fetch, not the age of the underlying model; serial output includes the
model's UTC time. Data is discarded after 30 minutes without a successful
fetch, and the outdoor page shows `Weather unavailable`. The provider describes
current conditions as based on 15-minute weather model data, so they may not
match conditions at your exact address or update immediately.

If the sensor is missing or returns invalid data, the display reports a sensor
error and the sketch retries. If the display fails to initialize, serial output
continues; reset after fixing it. Network failures are reported over serial,
and indoor measurements continue between network attempts. Network timeouts can
briefly delay updates; an I2C bus electrically held low can prevent operation.

Place the indoor sensor in freely circulating indoor air, away from direct sun,
windows, heaters, vents, the ESP32 and other heat sources. Allow it time to
equilibrate. Readings are indicative, not calibrated; temperature changes also
affect relative humidity.

## Troubleshooting

- **Nothing uploads:** verify the data-capable USB cable, board selection and
  serial port. Some boards require holding BOOT while uploading.
- **BME280 not found:** check power, ground, GPIO21/SDA, GPIO22/SCL, CSB to
  3V3, SDO to GND, and I2C pull-ups. Verify the chip is a BME280, not a
  BMP280; an I2C scanner alone cannot distinguish the two. The sketch expects
  `0x76` with SDO grounded. If SDO is instead connected to 3V3, change
  `BME_ADDRESS` to `0x77` and upload again; never connect SDO to both.
- **Blank OLED:** check power, pin labels, 3.3 V compatibility, I2C wiring and
  display address. If it is `0x3D`, change `OLED_ADDRESS`, upload and reset.
- **Outdoor unavailable:** inspect serial errors. Check credentials, 2.4 GHz
  Wi-Fi, valid coordinates, DNS, access to NTP and HTTPS, and Open-Meteo
  availability. HTTPS uses the ESP32 core's built-in CA bundle; an outdated
  core or incorrect clock can prevent certificate validation.
- **Unexpected readings:** check sensor placement, allow equilibration, and
  compare with another indoor instrument. Station pressure is not adjusted to
  sea level; outdoor values are model estimates, not local sensor readings.

References: [six-pin BME280 wiring](https://shillehtek.com/blogs/shillehtek-product-manuals/bme280-environmental-sensor-raspberry-pi-arduino-esp32-i2c-humidity-pressure-and-temperature-measurement),
[Open-Meteo API](https://open-meteo.com/en/docs).
