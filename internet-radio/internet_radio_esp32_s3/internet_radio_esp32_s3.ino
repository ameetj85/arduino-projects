/*
  ESP32-S3 Internet Radio
  Board:     ESP32-S3-DevKitC-1 with ESP32-S3-WROOM-1-N16R8
             (16 MB flash, 8 MB PSRAM)
  Amplifier: MAX98357A (I2S)      Display: SSD1306 128x64 (I2C)
  Wiring:    ../wiring-breadboard-esp32-s3.svg

  Libraries
    ESP32-audioI2S by schreibfaul1 (tested with 4.0.1)
      Arduino Library Manager lists it as "ESP32-audioI2S-master"
    Adafruit SSD1306, Adafruit GFX

  Arduino IDE settings (Tools menu) - the radio will not work without PSRAM
    Board:             ESP32S3 Dev Module
    Flash Size:        16MB (128Mb)
    Partition Scheme:  16M Flash (3MB APP/9.9MB FATFS)
    PSRAM:             OPI PSRAM
    USB CDC On Boot:   Disabled, with the cable in the port marked UART

  Command line board name
    esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi
*/
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Audio.h>

// ---------- 1. Your Wi-Fi (2.4 GHz only) ----------
// Copy secrets.example.h to secrets.h and put your details there.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

// ---------- 2. Your stations ----------
// http:// or https://, in MP3, AAC, FLAC, Opus, Vorbis or HLS (.m3u8)
struct Station {
  const char *name;
  const char *url;
};

const Station STATIONS[] = {
  {"Radio Paradise",    "http://stream.radioparadise.com/mp3-128"},                 // MP3
  {"RP Mellow Mix",     "https://stream.radioparadise.com/mellow-128"},             // AAC, https
  {"RP Rock Mix",       "https://stream.radioparadise.com/rock-128"},               // AAC, https
  {"KEXP Seattle",      "https://kexp-mp3-128.streamguys1.com/kexp128.mp3"},        // MP3, https
  {"FIP Paris",         "https://icecast.radiofrance.fr/fip-hifi.aac"},             // AAC, https
  {"FIP Jazz",          "https://stream.radiofrance.fr/fipjazz/fipjazz_hifi.m3u8"}, // HLS
  {"Swiss Classic",     "http://stream.srg-ssr.ch/m/rsc_de/mp3_128"},               // MP3
  {"BBC World Service", "http://stream.live.vc.bbcmedia.co.uk/bbc_world_service"},  // MP3
};
const int STATION_COUNT = sizeof(STATIONS) / sizeof(STATIONS[0]);

// ---------- 3. Pins (GPIO numbers, as printed on the board) ----------
const int PIN_I2S_LRC  = 4;
const int PIN_I2S_BCLK = 5;
const int PIN_I2S_DIN  = 6;
const int PIN_SDA      = 8;
const int PIN_SCL      = 9;
const int PIN_PREV     = 15;
const int PIN_NEXT     = 16;
const int PIN_VOL_DOWN = 17;
const int PIN_VOL_UP   = 18;

// ---------- 4. Settings ----------
const uint8_t  OLED_ADDRESS   = 0x3C;       // some modules use 0x3D
const int      VOLUME_MAX     = 20;
const int      VOLUME_DEFAULT = 14;
const uint32_t RETRY_MS       = 2000;       // pause before reconnecting
const uint32_t STALL_MS       = 15000;      // reconnect after this long without data
const uint32_t SAVE_DELAY_MS  = 5000;       // save settings after 5 s idle

// ---------- Shared between the two tasks ----------
enum RadioState { WAITING_WIFI, CONNECTING, PLAYING, RETRYING, AUDIO_FAILED };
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

Audio audio;                                // only audioTask may use this
Adafruit_SSD1306 display(128, 64, &Wire, -1);
Preferences prefs;
bool displayFound = false;

// ==================================================
//  Audio task: connects and feeds the player
// ==================================================
void setTitle(const char *text) {
  xSemaphoreTake(titleMutex, portMAX_DELAY);
  strlcpy(songTitle, text, sizeof(songTitle));
  xSemaphoreGive(titleMutex);
}

// The library calls this with news about the stream.
void onAudioInfo(Audio::msg_t m) {
  if (!m.msg) return;
  if (m.e == Audio::evt_streamtitle) {
    setTitle(m.msg);
    Serial.printf("Now playing: %s\n", m.msg);
  } else if (m.e == Audio::evt_info || m.e == Audio::evt_log) {
    Serial.printf("  %s\n", m.msg);           // handy for troubleshooting
  }
}

// Wait, but return early if the user picks another station.
void waitForRetry(int station) {
  uint32_t start = millis();
  while (millis() - start < RETRY_MS && currentStation == station) delay(20);
}

void audioTask(void *) {
  Audio::audio_info_callback = onAudioInfo;
  if (!audio.setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN)) {
    Serial.println("Audio failed to start - set Tools > PSRAM to OPI PSRAM");
    radioState = AUDIO_FAILED;
    vTaskDelete(NULL);
    return;
  }
  audio.setVolumeSteps(VOLUME_MAX);

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {    // Wi-Fi reconnects by itself
      radioState = WAITING_WIFI;
      delay(200);
      continue;
    }

    int station = currentStation;
    int volume = currentVolume;
    radioState = CONNECTING;
    setTitle("");
    Serial.printf("Connecting to %s\n", STATIONS[station].name);
    audio.setVolume(volume);

    if (audio.connecttohost(STATIONS[station].url)) {
      uint32_t lastData = millis();
      while (currentStation == station && audio.isRunning()) {
        audio.loop();

        if (audio.inBufferFilled() > 0) {
          lastData = millis();
          radioState = PLAYING;
        } else if (millis() - lastData > STALL_MS) {
          Serial.println("No data from the station");
          break;
        }
        if (volume != currentVolume) {
          volume = currentVolume;
          audio.setVolume(volume);
        }
        delay(1);                           // let other tasks run
      }
    }
    audio.stopSong();

    if (currentStation == station) {        // failed or dropped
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
    case AUDIO_FAILED: strlcpy(text, "Audio failed. Check the PSRAM setting.", sizeof(text)); break;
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
  Serial.println("\nESP32-S3 Internet Radio");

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

  Serial.printf("PSRAM: %u bytes\n", (unsigned)ESP.getPsramSize());

  // Audio runs in its own task so the screen and buttons never block it.
  xTaskCreatePinnedToCore(audioTask, "radio", 16384, NULL, 1, NULL, 1);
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
