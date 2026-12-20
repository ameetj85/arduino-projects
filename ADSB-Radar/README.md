# Real-time air traffic radar (ESP32-S3 + ADS-B)

A 7-inch desk display that shows the real aircraft flying around your home, drawn
as a classic rotating radar. Aircraft appear only when the sweep line passes over
them, then slowly fade until the next pass.

![Screen layout, rendered on a PC by the sketch's drawing code from live data](preview.png)

*This picture was rendered on a PC by the sketch's own drawing code, using a real
server reply. It is not a photo of the board.*

## What you see

| Area | Meaning |
|---|---|
| **REAL ADS-B** / **AC** | Data status and number of aircraft in range. The status turns red and reads `NO WI-FI` or `NO DATA` when something is wrong. |
| **Radar dial** | Your home is the centre and north (0°) is up. Each ring is one fifth of the range. |
| **RANGE/AC** | How many aircraft are in the near, middle and far third of the range. |
| **Compass**, **SWEEP** | Orientation, and the current angle of the sweep line. |
| **DETECTED AIRCRAFT** | The 12 nearest aircraft, closest first: callsign, distance (km), altitude (ft), ground speed (knots), aircraft type, latitude and longitude. |
| **Home** and **TIME** | The radar's centre position, and local time from the Internet. |

Dot colours show altitude: **orange** below 10,000 ft, **green** from 10,000 to
30,000 ft, **blue** above that, and **grey** if the aircraft does not report it.
`--` in the table means the value was not received.

## Parts

- **7.0" 800x480 ESP32-S3 display board, part number DIS08070H**, sold as IDEAQUX
  and as the Elecrow CrowPanel 7.0" Basic. It has an ESP32-S3-WROOM-1-N4R8 module
  (4 MB flash, 8 MB PSRAM).
- A USB-C cable that carries **data**, not just charging.
- A 2.4 GHz Wi-Fi network with Internet access.

You do not need an antenna or a radio receiver. The CrowPanel *Advance* 7.0" is a
different board and will not work with this sketch's pin settings.

## Wiring

There is nothing to wire. The display is already connected inside the board, so
the USB-C cable is the only connection.

![One USB-C cable connects the board; aircraft data arrives over Wi-Fi](wiring.svg)

## Install

1. In the Arduino IDE, install the **esp32** boards package by Espressif
   (tested with 3.3.12).
2. In the Library Manager, install **LovyanGFX** (tested with 1.3.1) and
   **ArduinoJson** version 7 (tested with 7.4.3).
3. Copy `secrets.example.h` to `secrets.h` in the same folder. Fill in your Wi-Fi
   name and password, home name, latitude, longitude and time zone. To find your
   coordinates, right-click your home in Google Maps. Git ignores `secrets.h`.
4. Open `ADSB-Radar.ino` and set these in the **Tools** menu:

   | Setting | Value |
   |---|---|
   | Board | ESP32S3 Dev Module |
   | Flash Size | 4MB (32Mb) |
   | Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
   | **PSRAM** | **OPI PSRAM** (the sketch cannot run without it) |
   | USB CDC On Boot | Disabled |

5. Connect the board, choose its port and click **Upload**. If uploading does not
   start, hold **BOOT**, tap **RESET**, release **BOOT** and try again.

Or with Arduino CLI, replacing `COM3` with your port:

```text
arduino-cli compile --fqbn esp32:esp32:esp32s3:PSRAM=opi,FlashSize=4M,PartitionScheme=huge_app .
arduino-cli upload --fqbn esp32:esp32:esp32s3:PSRAM=opi,FlashSize=4M,PartitionScheme=huge_app --port COM3 .
```

The dial appears at once. Aircraft follow after Wi-Fi connects, the first download
finishes and the sweep reaches them.

## Settings

These are near the top of `ADSB-Radar.ino`:

| Setting | Default | Purpose |
|---|---|---|
| Range | 100 km | Radius of the dial, up to 460 km. Use 40–60 km near a busy airport. |
| Sweep time | 6000 ms | One full revolution. |
| Ground traffic | `false` | `true` also shows aircraft on the ground. |
| `BRIGHTNESS` | 255 | Backlight, 0–255. |
| `FETCH_INTERVAL_MS` | 10000 | Time between downloads. The servers are free and shared, so please do not go below 5000. |

## How it works

**Where the data comes from.** Most aircraft broadcast their position, altitude,
speed and identity by radio. This is called ADS-B. Volunteers around the world
receive these signals and share them online. Every 10 seconds the board asks
[adsb.lol](https://www.adsb.lol/) for the aircraft near you. If that fails, it asks
[adsb.fi](https://adsb.fi/). Neither needs an account or key. Aircraft type comes
from the server's database, not from the aircraft.

**From position to dot.** For each aircraft the sketch calculates the distance and
compass bearing from your home. Distance sets how far the dot is from the centre,
and bearing sets its angle.

**The radar effect.** The sketch remembers the angle of the sweep in the previous
frame. Any aircraft whose bearing lies between that angle and the current one has
just been crossed, so it is drawn at its latest position at full brightness. It then
fades until the next pass. An aircraft that has left is removed when the sweep
reaches its old position. The table on the right updates with each download.

**Keeping it smooth.** The ESP32-S3 has two processor cores. One downloads data and
the other draws, so the sweep keeps turning during a download. Pictures are built in
fast internal memory, in strips 40 pixels high, and then copied to the screen. This
avoids flicker.

| File | Contents |
|---|---|
| `ADSB-Radar.ino` | Settings, Wi-Fi, downloading and the main loop |
| `aircraft.h` | Aircraft data, distance and bearing, reading the server reply |
| `radar_ui.h` | Everything drawn on the screen |
| `board_crowpanel7.h` | Display pins and timing for this board |
| `secrets.h` | Your private details (you create this) |

## Troubleshooting

Open the Serial Monitor at **115200 baud** first. It reports most problems.

| Problem | What to try |
|---|---|
| `No PSRAM` message, dark screen | Set **PSRAM** to **OPI PSRAM** and upload again. |
| Dark screen, no message | Check that the label on the board says DIS08070H, 7.0" Basic. |
| Picture jitters or drifts sideways | In `board_crowpanel7.h`, change `PIXEL_CLOCK_HZ` to `12000000`. Elecrow uses that value on boards older than V3.0. |
| `NO WI-FI` | Check the name and password. The board cannot use 5 GHz networks. |
| `NO DATA` | The servers may be down or limiting requests. The sketch retries by itself, waiting up to 80 seconds. |
| `AC: 0` | Check the signs of your coordinates (west and south are negative), or increase the range. |
| An aircraft you can see is missing | It may not send ADS-B, or no volunteer receiver may be near enough. |
| Wrong time | Check `TIME_ZONE` in `secrets.h`. |

## Good to know

- **Not for navigation or safety.** Data is delayed by several seconds and is
  incomplete.
- **Privacy:** your home coordinates are sent to the data servers with each request
  and are shown on the screen. Use a nearby landmark if you prefer.
- Check the data services' current terms before any commercial use.

## Credits

The layout is inspired by Mirko Pavleski's
[Real-Time Air Traffic Radar](https://www.hackster.io/mircemk/real-time-air-traffic-radar-using-esp32-ads-b-data-7148f8).
This sketch was written separately. Display pins and timing come from
[Elecrow's example code](https://github.com/Elecrow-RD/CrowPanel-ESP32-Display-Course-File).
