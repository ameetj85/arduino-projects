// Analog watch with a weekday and date window.
//
// ESP32-WROOM-32D + DS3231 RTC (I2C) + Waveshare 1.28inch LCD Module (GC9A01, SPI).
// Wiring: see README.md and wiring.svg. The drawing code is in watch_face.h.
//
// Libraries: Adafruit GC9A01A, Adafruit GFX Library, Adafruit BusIO, RTClib.
//
// To set the clock, send this in the Serial Monitor (115200 baud, newline):
//   SET 2026-12-16 14:30:00        (24-hour local time)
// The sketch also prints the local date and time every few seconds.

#include <Adafruit_GC9A01A.h>
#include <RTClib.h>
#include <SPI.h>
#include <Wire.h>
#include <stdlib.h>
#include <time.h>

#include "watch_face.h"

// ---- Configuration --------------------------------------------------------
// Time zone as a POSIX TZ string; daylight saving is applied automatically.
// Default: US Eastern. UK: "GMT0BST,M3.5.0/1,M10.5.0"  India: "IST-5:30"
constexpr char TIME_ZONE[] = "EST5EDT,M3.2.0,M11.1.0";

constexpr int8_t TFT_CLK  = 18;
constexpr int8_t TFT_DIN  = 23;
constexpr int8_t TFT_CS   = 5;
constexpr int8_t TFT_DC   = 17;
constexpr int8_t TFT_RST  = 16;
constexpr int8_t TFT_BL   = 4;    // backlight, dimmed with PWM
constexpr int8_t RTC_SDA  = 21;
constexpr int8_t RTC_SCL  = 22;

constexpr uint8_t BRIGHTNESS = 80;         // backlight, 0-100 percent
constexpr uint32_t TFT_SPI_HZ = 20000000;  // lower this if the picture is corrupt
constexpr uint8_t ROTATION = 0;            // 0-3, quarter turns

constexpr unsigned long PRINT_INTERVAL = 5000;  // ms between times sent over serial
// ---------------------------------------------------------------------------

constexpr uint32_t BACKLIGHT_PWM_HZ = 5000;
constexpr uint8_t BACKLIGHT_PWM_BITS = 8;
constexpr unsigned long POLL_INTERVAL = 50;
constexpr unsigned long RTC_RETRY_INTERVAL = 1000;
constexpr uint8_t DS3231_I2C_ADDRESS = 0x68;

static_assert(BRIGHTNESS <= 100, "BRIGHTNESS is a percentage");
static_assert(SCREEN_SIZE % BAND_HEIGHT == 0, "BAND_HEIGHT must divide SCREEN_SIZE");

Adafruit_GC9A01A tft(&SPI, TFT_DC, TFT_CS, TFT_RST);
RTC_DS3231 rtc;
uint16_t bandPixels[SCREEN_SIZE * BAND_HEIGHT];

bool rtcReady = false;
bool redraw = true;

// The RTC keeps UTC, so daylight-saving changes never need to rewrite it.
DateTime localToUtc(const DateTime &local) {
  struct tm parts = {};
  parts.tm_year = local.year() - 1900;
  parts.tm_mon = local.month() - 1;
  parts.tm_mday = local.day();
  parts.tm_hour = local.hour();
  parts.tm_min = local.minute();
  parts.tm_sec = local.second();
  parts.tm_isdst = -1;            // let the time zone rules decide
  return DateTime((uint32_t)mktime(&parts));
}

// A disconnected RTC would otherwise return garbage from rtc.now().
bool rtcResponds() {
  Wire.beginTransmission(DS3231_I2C_ADDRESS);
  return Wire.endTransmission() == 0;
}

void connectRtc() {
  rtcReady = rtcResponds() && rtc.begin(&Wire);
  if (!rtcReady) {
    Serial.println(F("ERROR: DS3231 not found; retrying. Check SDA/SCL and power."));
    return;
  }
  Serial.println(F("DS3231 found."));
  if (rtc.lostPower()) {
    rtc.adjust(localToUtc(DateTime(F(__DATE__), F(__TIME__))));
    Serial.println(F("WARNING: RTC had lost power; set to the sketch's compile time."));
    Serial.println(F("Check it, and correct it with: SET YYYY-MM-DD HH:MM:SS"));
  }
}

// Returns false if the RTC is missing or holds an invalid time.
bool readLocalTime(struct tm &local) {
  if (!rtcReady) return false;
  if (!rtcResponds()) {
    rtcReady = false;
    Serial.println(F("ERROR: DS3231 stopped responding."));
    return false;
  }
  const DateTime utc = rtc.now();
  if (!utc.isValid()) return false;

  const time_t seconds = utc.unixtime();
  localtime_r(&seconds, &local);
  return true;
}

WatchTime readTime() {
  WatchTime result = {};
  struct tm local;
  if (!readLocalTime(local)) return result;
  result.valid = true;
  result.hour = local.tm_hour;
  result.minute = local.tm_min;
  result.second = local.tm_sec;
  result.day = local.tm_mday;
  result.weekday = local.tm_wday;
  return result;
}

// Example: 2026-12-16 14:30:00 EST
void printTime() {
  struct tm local;
  if (!readLocalTime(local)) return;
  char text[40];
  strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S %Z", &local);
  Serial.println(text);
}

void showWatch(const WatchTime &t) {
  for (int top = 0; top < SCREEN_SIZE; top += BAND_HEIGHT) {
    Band band = {bandPixels, top};
    drawWatch(band, t);
    tft.drawRGBBitmap(0, top, bandPixels, SCREEN_SIZE, BAND_HEIGHT);
  }
}

void processCommand(const char *command) {
  int year, month, day, hour, minute, second;
  if (sscanf(command, "SET %d-%d-%d %d:%d:%d",
             &year, &month, &day, &hour, &minute, &second) == 6 &&
      year >= 2000 && year <= 2099 && month >= 1 && month <= 12 &&
      day >= 1 && day <= 31 && hour >= 0 && hour <= 23 &&
      minute >= 0 && minute <= 59 && second >= 0 && second <= 59) {
    const DateTime local(year, month, day, hour, minute, second);
    if (local.isValid()) {
      if (!rtcReady) {
        Serial.println(F("ERROR: DS3231 not found; time not set."));
        return;
      }
      rtc.adjust(localToUtc(local));
      redraw = true;
      Serial.println(F("Time set."));
      return;
    }
  }
  Serial.println(F("Usage: SET YYYY-MM-DD HH:MM:SS   (24-hour local time)"));
}

void handleSerial() {
  static char buffer[40];
  static size_t length = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') {
      buffer[length] = '\0';
      if (length > 0) processCommand(buffer);
      length = 0;
    } else if (length < sizeof(buffer) - 1) {
      buffer[length++] = c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  setenv("TZ", TIME_ZONE, 1);
  tzset();

  // Keep the backlight off until the first face has been drawn.
  ledcAttach(TFT_BL, BACKLIGHT_PWM_HZ, BACKLIGHT_PWM_BITS);
  ledcWrite(TFT_BL, 0);

  SPI.begin(TFT_CLK, -1, TFT_DIN, -1);   // the display is never read
  tft.begin(TFT_SPI_HZ);
  tft.setRotation(ROTATION);

  Wire.begin(RTC_SDA, RTC_SCL);
  connectRtc();
}

void loop() {
  static unsigned long lastPoll = 0, lastRetry = 0, lastPrint = 0;
  static WatchTime shown = {};

  handleSerial();

  const unsigned long now = millis();
  if (!rtcReady && now - lastRetry >= RTC_RETRY_INTERVAL) {
    lastRetry = now;
    connectRtc();
  }
  if (now - lastPrint >= PRINT_INTERVAL) {
    lastPrint = now;
    printTime();
  }
  if (!redraw && now - lastPoll < POLL_INTERVAL) return;
  lastPoll = now;

  const WatchTime current = readTime();
  if (redraw || current.valid != shown.valid || current.second != shown.second) {
    redraw = false;
    shown = current;
    showWatch(current);
    ledcWrite(TFT_BL, BRIGHTNESS * 255 / 100);
  }
}
