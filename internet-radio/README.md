# ESP32 Internet Radio (ESP32-WROOM, 30-pin DevKit)

A Wi-Fi radio you can build on a breadboard. It plays live MP3 stations through a small speaker, shows the station and song title on an OLED screen, and has four buttons for station and volume. No soldering is needed beyond header pins, if your modules came without them fitted.

**Contents**

1. [How it works](#1-how-it-works)
2. [Components](#2-components)
3. [Wiring](#3-wiring)
4. [Set up the software](#4-set-up-the-software)
5. [The sketch](#5-the-sketch)
6. [Upload and first run](#6-upload-and-first-run)
7. [Using the radio](#7-using-the-radio)
8. [Adding your own stations](#8-adding-your-own-stations)
9. [Troubleshooting](#9-troubleshooting)
10. [Limits and upgrades](#10-limits-and-upgrades)

---

## 1. How it works

```text
 Internet ──Wi-Fi──> ESP32 ──I2S (digital audio)──> MAX98357A ──> Speaker
                       │                            (DAC + amp)
                       ├──I2C──> OLED (station, song, volume)
                       └──GPIO── 4 buttons
```

1. The ESP32 joins your Wi-Fi and opens a station's stream, which is an MP3 file that never ends.
2. It keeps about two seconds of stream in memory when it can, to ride out network hiccups.
3. It decodes the MP3 into raw audio samples.
4. It sends the samples over **I2S**, a three-wire digital audio link, to the MAX98357A.
5. The MAX98357A converts them to an analogue signal and amplifies it for the speaker.

Song titles arrive inside the same stream, so the display needs no extra service or account.

---

## 2. Components

| Qty | Part | Notes |
|---|---|---|
| 1 | ESP32-WROOM-32 DevKit, 30-pin | "DOIT ESP32 DevKit V1" style |
| 1 | MAX98357A I2S amplifier module | 7-pin header; contains both the DAC and the amplifier |
| 1 | Speaker, 8 Ω, 3 W | 4 Ω is louder but draws more current |
| 1 | 0.96" OLED, 128x64, I2C, SSD1306 | 4-pin version. Optional: the radio also works without it |
| 4 | Tactile push button, 6 mm, 4-leg | |
| 1 | Electrolytic capacitor, 470 µF, 10 V or higher | Steadies the 5 V supply on loud passages |
| 1 | Full-size breadboard (63 columns, 830 holes) | |
| ~25 | Male-to-male jumper wires | |
| 1 | USB **data** cable to fit your DevKit | Charge-only cables will not upload |
| 1 | 5 V USB power supply, 2 A | For use away from the computer |

You also need a **2.4 GHz** Wi-Fi network. The ESP32 cannot see 5 GHz networks.

> **Buying the amplifier:** make sure it is the MAX98357**A** with *I2S* input. The similar-looking PAM8403 is an analogue amplifier and will not work here.

---

## 3. Wiring

**Unplug USB before wiring.** Open the diagram in a browser to zoom in.

![Breadboard wiring diagram](wiring-breadboard.svg)

### Connection table

**Power**

| From | To |
|---|---|
| ESP32 **VIN** | Top **+** rail (this rail is **5 V**) |
| ESP32 **GND** (next to VIN) | Top **-** rail |
| ESP32 **3V3** | Bottom **+** rail (this rail is **3.3 V**) |
| ESP32 **GND** (next to 3V3) | Bottom **-** rail |
| Capacitor long leg (+) | Top **+** rail |
| Capacitor striped leg (-) | Top **-** rail |

**MAX98357A amplifier**

| Amplifier pin | To |
|---|---|
| LRC | ESP32 D25 |
| BCLK | ESP32 D26 |
| DIN | ESP32 D27 |
| GAIN | Leave unconnected (9 dB gain) |
| SD | Leave unconnected (mixes left and right into mono) |
| GND | Top **-** rail |
| VIN | Top **+** rail (5 V) |
| Speaker terminals + and - | The two speaker wires |

**OLED**

| OLED pin | To |
|---|---|
| GND | Bottom **-** rail |
| VCC | Bottom **+** rail (3.3 V) |
| SCL | ESP32 D22 |
| SDA | ESP32 D21 |

**Buttons** (the other side of each button goes to the top **-** rail)

| Button | ESP32 pin |
|---|---|
| Previous station | D23 |
| Next station | D19 |
| Volume down | D18 |
| Volume up | D4 |

The buttons need no resistors, because the sketch turns on the ESP32's internal pull-ups.

### Four things to get right

- **The two + rails carry different voltages.** Top is 5 V, bottom is 3.3 V. Never join them: 5 V on a 3.3 V pin can destroy the ESP32. The two - rails are already joined through the ESP32.
- **Capacitor polarity.** The stripe marks the negative leg. A reversed electrolytic capacitor can burst.
- **Never connect either speaker terminal to GND.** Both are driven by the amplifier, and grounding one can damage it.
- **Wire by printed name, not by position.** Pin order differs between brands, especially GND and VCC on OLED modules.

### Breadboard tips

- The diagram assumes the DevKit's pin rows are 0.9 in apart, so it sits in rows b and i with one free row on each side. If yours is wider (1.0 in), place it across two breadboards side by side.
- On some boards the power rails are split in the middle. If the red and blue lines have a gap, bridge each one with a short jumper.
- Place each button across the centre gap. The diagram uses two diagonally opposite legs, which works whichever way round the button sits.

### Why these pins?

GPIO 0, 2, 5, 12 and 15 affect how the ESP32 boots, GPIO 6 to 11 are used by its flash memory, and GPIO 34 to 39 are input-only without pull-ups. This project avoids all of them.

---

## 4. Set up the software

The steps below use the Arduino IDE 2.

1. **Add ESP32 support.** In **File > Preferences**, paste this into *Additional boards manager URLs*:

   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

2. Open **Tools > Board > Boards Manager**, search for `esp32`, and install **esp32 by Espressif Systems**.
3. Open **Tools > Manage Libraries** and install:

   | Library | Tested version |
   |---|---|
   | ESP8266Audio by Earle F. Philhower, III | 2.4.3 |
   | Adafruit SSD1306 (accept its dependencies) | 2.5.18 |
   | Adafruit GFX Library | 2.0.1 |

The sketch was compiled with ESP32 core **3.3.12**. It needs a 3.x core; 2.x will not work. If a newer core gives compile errors, choose 3.3.12 in Boards Manager.

> **Why not the ESP32-audioI2S library?** Many tutorials use it, but current versions require PSRAM (extra memory), which standard ESP32-WROOM modules do not have. ESP8266Audio works without it and, despite its name, supports the ESP32.

---

## 5. The sketch

Open [internet_radio/internet_radio.ino](internet_radio/internet_radio.ino) in the Arduino IDE. The same code is shown below for reference. Arduino sketches are written in C++, which is closely based on C.

Change `WIFI_SSID` and `WIFI_PASSWORD` near the top to match your network.

```cpp
/*
  ESP32 Internet Radio
  Board:     ESP32-WROOM-32 DevKit (no PSRAM needed)
  Amplifier: MAX98357A (I2S)      Display: SSD1306 128x64 (I2C)
  Libraries: ESP8266Audio, Adafruit SSD1306, Adafruit GFX
*/
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <AudioFileSourceICYStream.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>

// ---------- 1. Your Wi-Fi (2.4 GHz only) ----------
const char *WIFI_SSID     = "your-network-name";
const char *WIFI_PASSWORD = "your-password";

// ---------- 2. Your stations (http:// and MP3 only) ----------
struct Station {
  const char *name;
  const char *url;   // up to 127 characters
};

const Station STATIONS[] = {
  {"Radio Paradise",    "http://stream.radioparadise.com/mp3-128"},
  {"KEXP Seattle",      "http://kexp-mp3-128.streamguys1.com/kexp128.mp3"},
  {"FIP Paris",         "http://icecast.radiofrance.fr/fip-midfi.mp3"},
  {"Swiss Jazz",        "http://stream.srg-ssr.ch/m/rsj/mp3_128"},
  {"Swiss Classic",     "http://stream.srg-ssr.ch/m/rsc_de/mp3_128"},
  {"BBC World Service", "http://stream.live.vc.bbcmedia.co.uk/bbc_world_service"},
};
const int STATION_COUNT = sizeof(STATIONS) / sizeof(STATIONS[0]);

// ---------- 3. Pins (GPIO numbers) ----------
const int PIN_I2S_LRC  = 25;
const int PIN_I2S_BCLK = 26;
const int PIN_I2S_DIN  = 27;
const int PIN_SDA      = 21;
const int PIN_SCL      = 22;
const int PIN_PREV     = 23;
const int PIN_NEXT     = 19;
const int PIN_VOL_DOWN = 18;
const int PIN_VOL_UP   = 4;

// ---------- 4. Settings ----------
const uint8_t  OLED_ADDRESS   = 0x3C;       // some modules use 0x3D
const int      VOLUME_MAX     = 10;
const int      VOLUME_DEFAULT = 4;
const uint32_t STREAM_BUFFER  = 32 * 1024;  // about 2 s of 128 kbps audio
const uint32_t RETRY_MS       = 2000;       // pause before reconnecting
const uint32_t SAVE_DELAY_MS  = 5000;       // save settings after 5 s idle

// ---------- Shared between the two tasks ----------
enum RadioState { WAITING_WIFI, CONNECTING, PLAYING, RETRYING };
volatile RadioState radioState = WAITING_WIFI;
volatile int currentStation = 0;
volatile int currentVolume  = VOLUME_DEFAULT;

SemaphoreHandle_t titleMutex;
char songTitle[128] = "";                   // always protected by titleMutex

struct Button {
  int pin;
  bool repeats;          // keep firing while held down?
  bool lastReading;
  bool pressed;
  uint32_t changedAt;
  uint32_t nextRepeat;
};

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Preferences prefs;
bool displayFound = false;

// ==================================================
//  Audio task: connects, decodes and plays
// ==================================================
void setTitle(const char *text) {
  xSemaphoreTake(titleMutex, portMAX_DELAY);
  strlcpy(songTitle, text, sizeof(songTitle));
  xSemaphoreGive(titleMutex);
}

// The library calls this when the station sends a new song title.
void onMetadata(void *, const char *type, bool, const char *text) {
  if (strcmp(type, "StreamTitle") == 0) {
    setTitle(text);
    Serial.printf("Now playing: %s\n", text);
  }
}

// Ears are more sensitive at low levels, so square the volume.
float volumeToGain(int volume) {
  if (volume <= 0) return 0.0f;
  float level = (float)volume / VOLUME_MAX;
  return max(level * level, 1.0f / 64.0f);  // 1/64 is the smallest step
}

// Wait, but return early if the user picks another station.
void waitForRetry(int station) {
  uint32_t start = millis();
  while (millis() - start < RETRY_MS && currentStation == station) delay(20);
}

void audioTask(void *) {
  // Allocated once and reused, so memory does not fragment.
  uint8_t *streamBuffer = (uint8_t *)malloc(STREAM_BUFFER);
  void *decoderMemory = malloc(AudioGeneratorMP3::preAllocSize());
  if (!streamBuffer || !decoderMemory) {
    Serial.println("Not enough memory - lower STREAM_BUFFER");
    vTaskDelete(NULL);
    return;
  }

  AudioOutputI2S *output = new AudioOutputI2S();
  output->SetBuffers(8, 2304);              // about 0.1 s of decoded audio
  output->SetPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {    // Wi-Fi reconnects by itself
      radioState = WAITING_WIFI;
      delay(200);
      continue;
    }

    int station = currentStation;
    radioState = CONNECTING;
    setTitle("");
    Serial.printf("Connecting to %s\n", STATIONS[station].name);

    AudioFileSourceICYStream *stream = new AudioFileSourceICYStream();
    stream->RegisterMetadataCB(onMetadata, NULL);
    stream->useHTTP10();                    // avoids "chunked" streams
    if (!stream->open(STATIONS[station].url)) {
      Serial.println("Could not open the stream");
      delete stream;
      radioState = RETRYING;
      waitForRetry(station);
      continue;
    }

    AudioFileSourceBuffer *buffer =
        new AudioFileSourceBuffer(stream, streamBuffer, STREAM_BUFFER);
    AudioGeneratorMP3 *mp3 = new AudioGeneratorMP3(
        decoderMemory, AudioGeneratorMP3::preAllocSize());

    int volume = currentVolume;
    output->SetGain(volumeToGain(volume));

    if (mp3->begin(buffer, output)) {
      radioState = PLAYING;
      while (currentStation == station && mp3->loop()) {
        if (volume != currentVolume) {
          volume = currentVolume;
          output->SetGain(volumeToGain(volume));
        }
        delay(1);                           // let other tasks run
      }
    }

    mp3->stop();
    delete mp3;
    delete buffer;
    delete stream;

    if (currentStation == station) {        // the stream dropped
      Serial.println("Stream stopped, retrying");
      radioState = RETRYING;
      waitForRetry(station);
    }
  }
}

// ==================================================
//  Buttons
// ==================================================
Button btnPrev    = {PIN_PREV,     false, false, false, 0, 0};
Button btnNext    = {PIN_NEXT,     false, false, false, 0, 0};
Button btnVolDown = {PIN_VOL_DOWN, true,  false, false, 0, 0};
Button btnVolUp   = {PIN_VOL_UP,   true,  false, false, 0, 0};

// Returns true once per press, and repeatedly while held if enabled.
bool buttonFired(Button &b) {
  uint32_t now = millis();
  bool reading = digitalRead(b.pin) == LOW; // pressed connects to GND

  if (reading != b.lastReading) {
    b.lastReading = reading;
    b.changedAt = now;
  }
  if (now - b.changedAt >= 30 && reading != b.pressed) {  // debounce
    b.pressed = reading;
    b.nextRepeat = now + 500;
    return b.pressed;
  }
  if (b.pressed && b.repeats && (int32_t)(now - b.nextRepeat) >= 0) {
    b.nextRepeat = now + 150;
    return true;
  }
  return false;
}

// ==================================================
//  Display
// ==================================================
// The built-in font is ASCII only, so show other characters as '?'.
void toAscii(char *text) {
  char *out = text;
  for (const char *in = text; *in; in++) {
    uint8_t c = (uint8_t)*in;
    if (c >= 0x80 && c < 0xC0) continue;    // rest of a UTF-8 character
    *out++ = (c < 0x80) ? (char)c : '?';
  }
  *out = '\0';
}

void drawScreen() {
  if (!displayFound) return;

  char text[128];
  switch (radioState) {
    case WAITING_WIFI: strlcpy(text, "Connecting to Wi-Fi...", sizeof(text));   break;
    case CONNECTING:   strlcpy(text, "Opening station...", sizeof(text));       break;
    case RETRYING:     strlcpy(text, "No signal, retrying...", sizeof(text));   break;
    default:
      xSemaphoreTake(titleMutex, portMAX_DELAY);
      strlcpy(text, songTitle, sizeof(text));
      xSemaphoreGive(titleMutex);
      if (text[0] == '\0') strlcpy(text, "Playing", sizeof(text));
  }
  toAscii(text);
  if (strlen(text) > 84) text[84] = '\0';   // 4 lines of 21 characters

  display.clearDisplay();
  display.setCursor(0, 0);
  display.printf("%d/%d %.17s", currentStation + 1, STATION_COUNT,
                 STATIONS[currentStation].name);
  display.drawFastHLine(0, 11, 128, SSD1306_WHITE);
  display.setCursor(0, 16);
  display.print(text);

  display.setCursor(0, 56);
  display.print("VOL");
  display.drawRect(24, 56, 104, 8, SSD1306_WHITE);
  display.fillRect(26, 58, 100 * currentVolume / VOLUME_MAX, 4, SSD1306_WHITE);
  display.display();
}

// ==================================================
//  Setup and main loop
// ==================================================
void setup() {
  Serial.begin(115200);
  Serial.println("\nESP32 Internet Radio");

  const int buttonPins[] = {PIN_PREV, PIN_NEXT, PIN_VOL_DOWN, PIN_VOL_UP};
  for (int pin : buttonPins) pinMode(pin, INPUT_PULLUP);

  // Restore the last station and volume.
  prefs.begin("radio", false);
  currentStation = constrain(prefs.getInt("station", 0), 0, STATION_COUNT - 1);
  currentVolume  = constrain(prefs.getInt("volume", VOLUME_DEFAULT), 0, VOLUME_MAX);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.beginTransmission(OLED_ADDRESS);
  displayFound = (Wire.endTransmission() == 0);
  if (displayFound) {
    displayFound = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS);
    display.setTextColor(SSD1306_WHITE);
  } else {
    Serial.println("OLED not found, continuing without it");
  }

  titleMutex = xSemaphoreCreateMutex();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                     // steadier streaming
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Audio runs in its own task so the screen and buttons never block it.
  xTaskCreatePinnedToCore(audioTask, "audio", 10240, NULL, 1, NULL, 1);
}

void loop() {
  static uint32_t lastDraw = 0;
  static uint32_t changedAt = 0;
  static bool unsaved = false;

  int station = currentStation;
  int volume = currentVolume;
  if (buttonFired(btnPrev))    station = (station + STATION_COUNT - 1) % STATION_COUNT;
  if (buttonFired(btnNext))    station = (station + 1) % STATION_COUNT;
  if (buttonFired(btnVolDown)) volume = max(volume - 1, 0);
  if (buttonFired(btnVolUp))   volume = min(volume + 1, VOLUME_MAX);

  bool changed = (station != currentStation) || (volume != currentVolume);
  if (changed) {
    currentStation = station;
    currentVolume = volume;
    unsaved = true;
    changedAt = millis();
  }

  if (changed || millis() - lastDraw >= 500) {
    lastDraw = millis();
    drawScreen();
  }

  // Wait until the user has finished, to limit wear on the flash memory.
  if (unsaved && millis() - changedAt >= SAVE_DELAY_MS) {
    prefs.putInt("station", currentStation);
    prefs.putInt("volume", currentVolume);
    unsaved = false;
  }
  delay(5);
}
```

> **Keep your password private.** If you save the sketch in a Git repository, do not commit it with your real Wi-Fi details in it.

---

## 6. Upload and first run

1. Check the wiring once more, especially the 5 V and 3.3 V rails and the capacitor.
2. Connect the ESP32 by USB.
3. Choose **Tools > Board > esp32 > DOIT ESP32 DEVKIT V1**, then pick the COM port under **Tools > Port**.
4. Click **Upload**. If it waits at `Connecting...`, hold the **BOOT** button on the board until the upload starts.
5. Open **Tools > Serial Monitor** and set it to **115200 baud**. Press **EN** on the board to restart it.

You should see something like this, and hear audio a few seconds later:

```text
ESP32 Internet Radio
Connecting to Radio Paradise
Now playing: Artist - Song
```

**Prefer the command line?** Run the following from the folder that contains this guide, replacing `COM5` with your port from `arduino-cli board list`:

```powershell
arduino-cli lib install "ESP8266Audio" "Adafruit SSD1306" "Adafruit GFX Library"
arduino-cli compile --fqbn esp32:esp32:esp32doit-devkit-v1 internet_radio
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32doit-devkit-v1 internet_radio
```

---

## 7. Using the radio

| Button | Action |
|---|---|
| Previous / Next | Change station; wraps around at the ends of the list |
| Volume - / + | Press for one step, or hold to keep changing. Zero is mute |

The station and volume are saved five seconds after your last change and restored at power-on. If the stream or Wi-Fi drops, the radio keeps trying to reconnect.

Once it is programmed, it runs from any 5 V USB supply without a computer.

---

## 8. Adding your own stations

Add a line to the `STATIONS` list in the sketch and upload again:

```cpp
{"My Station", "http://example.com/stream.mp3"},
```

The address must:

- start with `http://`, not `https://`
- be an **MP3** stream, not AAC, HLS (`.m3u8`) or Ogg
- be the stream itself, not a web page or a playlist. If you have a `.pls` or `.m3u` file, open it in a text editor and copy the address inside
- be no longer than 127 characters

[radio-browser.info](https://www.radio-browser.info) is a free directory that lists each station's codec and stream address. Choose streams of 128 kbps or less for the most reliable playback.

To check an address on Windows, run this and stop it with Ctrl+C. Look for `Content-Type: audio/mpeg`:

```powershell
curl.exe -L -s -D - -o NUL http://stream.radioparadise.com/mp3-128
```

The six supplied stations were all responding with MP3 audio in December 2026. Stations do change their addresses, and some restrict listeners by country.

---

## 9. Troubleshooting

| Problem | Try this |
|---|---|
| No COM port appears | Use a USB data cable. Install the CP2102 or CH340 driver that matches the chip on your board. |
| Upload fails at `Connecting...` | Hold **BOOT** while the upload starts. |
| Stays on "Connecting to Wi-Fi" | Check the name and password, which are case-sensitive. Use a 2.4 GHz network. Networks with a sign-in page will not work. |
| "No signal, retrying" on one station | Its address has changed or is blocked. Check it as shown in section 8. |
| "No signal, retrying" on every station | Check that the Wi-Fi network has internet access. |
| Screen shows a song but there is no sound | Turn the volume up. Check LRC, BCLK and DIN, then 5 V at the amplifier's VIN. Check the speaker wires are tight. |
| Still silent with correct wiring | Some amplifier modules lack the resistor that enables them. Connect **SD** to the amplifier's **VIN**; it will then play the left channel only. |
| Crackling, or the ESP32 restarts when loud | Power is dipping. Use a 2 A supply and a short, thick cable, check the capacitor, or lower the volume. |
| Sound drops out now and then | Move closer to the router or choose a station with a lower bitrate. |
| Screen blank, sound works | Read the Serial Monitor. If it says `OLED not found`, check SDA, SCL and power, then try `0x3D` for `OLED_ADDRESS`. |
| Screen shows shifted or speckled text | The module may use an SH1106 chip, which needs a different display library. |
| A button acts as if held down | Use the diagonal legs, as in the diagram. Rotate the button 90 degrees if needed. |

**Test in stages.** If nothing works, disconnect the amplifier, OLED and buttons, and watch the Serial Monitor. The ESP32 should still connect and print song titles. Then add one part at a time.

---

## 10. Limits and upgrades

**Limits of this design**

- MP3 over plain HTTP only. Secure streams and other formats need more memory than a WROOM comfortably has.
- One speaker gives mono sound.
- Accented and non-Latin characters in song titles appear as `?`.

**Ideas for later**

- **Stereo:** add a second MAX98357A on the same three signal pins. One module's SD pin then selects the left channel and the other's the right; see the [MAX98357A datasheet](https://www.analog.com/en/products/max98357a.html) for the voltages.
- **Hi-fi output:** replace the amplifier with a PCM5102A DAC module to feed powered speakers or an amplifier.
- **More formats:** move to an ESP32-S3 board with PSRAM and the [ESP32-audioI2S](https://github.com/schreibfaul1/ESP32-audioI2S) library, which adds AAC, FLAC, Opus and HLS.
- **Enclosure:** a closed box behind the speaker noticeably improves the bass. Keep metal away from the ESP32's antenna.

**References**

- [ESP8266Audio library](https://github.com/earlephilhower/ESP8266Audio)
- [Arduino core for the ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/)
- [Adafruit MAX98357A guide](https://learn.adafruit.com/adafruit-max98357-i2s-class-d-mono-amp)
