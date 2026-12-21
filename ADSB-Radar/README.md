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
| **Radar dial** | Your home is the centre and north (0°) is up. Each ring is one fifth of the range. Red squares with codes mark the airports listed in `secrets.h`. |
| **RANGE/AC** | How many aircraft are in the near, middle and far third of the range. |
| **Compass**, **SWEEP** | Orientation, and the current angle of the sweep line. |
| **DETECTED AIRCRAFT** | The 12 nearest aircraft, closest first: callsign, distance (km), altitude (ft), ground speed (knots), aircraft type, latitude and longitude. |
| **Home** and **TIME** | The radar's centre position, and local time from the Internet. |

Dot colours show altitude: **orange** below 10,000 ft, **green** from 10,000 to
30,000 ft, **blue** above that, and **grey** if the aircraft does not report it.
`--` in the table means the value was not received.

**The RANGE/AC chart** (top right of the dial) shows how many aircraft are near,
middling and far. Each of its three columns covers one third of the range. The
number under a column is the outer edge of its band in km, so with the default
100 km range they read `33`, `67` and `100`. A column is a stack of short green
bars, and more bars means more aircraft in that band. A column holds at most 8
bars. If no band has more than 8 aircraft, one bar is one aircraft. If any band
has more, each bar stands for several aircraft (for example 3 each when the
busiest band has 20), so the columns then show the bands relative to each other.

The chart counts every aircraft in range from the latest download, not only the
dots the sweep has lit, and it updates every 10 seconds. Direction and altitude
are ignored. The three bands add up to the **AC:** number at the top left. A tall
first column means traffic is close overhead, for example aircraft climbing out
of a nearby airport.

**The SWEEP gauge** (bottom right of the dial) shows which way the sweep line is
pointing right now. The arrow in the small circle points the same way as the line,
and the yellow number is that direction as a compass bearing: `000` is north (up),
`090` east, `180` south and `270` west. The line turns clockwise once per sweep
time (6 seconds by default, about 60° per second), so the number counts from `000`
to `359` and starts again.

The sweep is only a visual effect timed by the board's clock, not a real antenna.
Aircraft data arrives over the Internet every 10 seconds, whatever the sweep is
doing. It does help you read the dial, though. A dot lights up when the line crosses
its bearing, so an aircraft due east of your home flashes when SWEEP reads about
`090`.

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
3. Create `secrets.h` and fill in your details, as described in
   [Your details (secrets.h)](#your-details-secretsh) below.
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

## Your details (secrets.h)

Your Wi-Fi password and home location live in `secrets.h`, which Git ignores so
they are never committed. The sketch will not compile until this file exists.

1. In the sketch folder, copy `secrets.example.h` and name the copy `secrets.h`:

   ```text
   copy secrets.example.h secrets.h      (Windows)
   cp secrets.example.h secrets.h        (macOS / Linux)
   ```

2. Open `secrets.h` (in the Arduino IDE it appears as a tab next to the sketch)
   and change each value below. Keep the quotes around text values, and the
   semicolon at the end of each line.

| Value | Type | What to enter | Example |
|---|---|---|---|
| `WIFI_SSID` | text | The exact name of your Wi-Fi network. It must be 2.4 GHz; the board cannot join 5 GHz networks. Names are case-sensitive. | `"MyHomeWiFi"` |
| `WIFI_PASSWORD` | text | The Wi-Fi password. Use `""` for an open network. | `"correct-horse-battery"` |
| `HOME_NAME` | text | A label for the radar's centre, shown on screen. Up to 20 characters; capitals look best. | `"OHRID"` |
| `HOME_LAT` | number | Latitude of the centre in decimal degrees, −90 to 90. **South is negative.** | `41.1171` |
| `HOME_LON` | number | Longitude of the centre in decimal degrees, −180 to 180. **West is negative.** | `20.8016` |
| `TIME_ZONE` | text | Your POSIX time-zone string, including daylight-saving rules (see the list below). | `"CET-1CEST,M3.5.0,M10.5.0/3"` |
| `AIRPORTS` | list | Airports to mark on the dial, one `{"CODE", latitude, longitude},` per line. The code is up to 4 characters (IATA such as `"JFK"` or ICAO such as `"KJFK"`). Airports outside the radar's range are skipped. Keep at least one line. | `{"OHD", 41.1800, 20.7423},` |

**Finding coordinates.** In Google Maps, right-click your home (or a nearby
landmark, for privacy) and click the numbers at the top of the menu to copy them,
for example `40.7128, -74.0060`. The first number is `HOME_LAT`, the second is
`HOME_LON`. Do the same for each airport. Four decimal places (about 10 m) is
plenty. Use a dot as the decimal separator, never a comma, and do not write N/S/E/W
or degree signs.

**Time-zone strings.** The format is the zone's name, its offset *west* of UTC
(so zones east of UTC are negative), then the daylight-saving rules. Common values:

| Region | `TIME_ZONE` |
|---|---|
| US Eastern | `"EST5EDT,M3.2.0,M11.1.0"` |
| US Central | `"CST6CDT,M3.2.0,M11.1.0"` |
| US Mountain | `"MST7MDT,M3.2.0,M11.1.0"` |
| US Arizona (no DST) | `"MST7"` |
| US Pacific | `"PST8PDT,M3.2.0,M11.1.0"` |
| UK and Ireland | `"GMT0BST,M3.5.0/1,M10.5.0"` |
| Central Europe | `"CET-1CEST,M3.5.0,M10.5.0/3"` |
| Eastern Europe | `"EET-2EEST,M3.5.0/3,M10.5.0/4"` |
| India | `"IST-5:30"` |
| Japan | `"JST-9"` |
| Sydney / Melbourne | `"AEST-10AEDT,M10.1.0,M4.1.0/3"` |

For other places, search for your city's "POSIX TZ string", or look it up in the
[list of zones](https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv).

A filled-in `secrets.h` for New York looks like this:

```cpp
#pragma once

const char *WIFI_SSID     = "MyHomeWiFi";
const char *WIFI_PASSWORD = "correct-horse-battery";

const char  *HOME_NAME = "NEW YORK";
const double HOME_LAT  = 40.7128;
const double HOME_LON  = -74.0060;

const char *TIME_ZONE = "EST5EDT,M3.2.0,M11.1.0";

const Airport AIRPORTS[] = {
  {"JFK", 40.6413, -73.7781},
  {"LGA", 40.7769, -73.8740},
  {"EWR", 40.6895, -74.1745},
};
```

After changing `secrets.h`, upload the sketch again for the changes to take effect.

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
