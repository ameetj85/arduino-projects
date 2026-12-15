/*
  NanoWeatherClock.ino
  ---------------------------------------------------------------------------
  Arduino Nano + DHT11 + DS3231 RTC + GME12864 1.3" OLED (SSD1306, I2C)

  Shows: date, time in US Eastern time (EST, with automatic EDT switching),
         temperature in degrees Fahrenheit, and relative humidity.

  WIRING (see wiring_diagram.svg)
    DHT11 3-pin module (pull-up resistor is already on the module)
            S   (signal/DATA) -> D2
            +   (VCC)         -> 5V
            -   (GND)         -> GND
            (pin order varies between modules. Follow the labels on yours.)
    DS3231  VCC -> 5V, GND -> GND, SDA -> A4, SCL -> A5
    OLED    VCC -> 5V, GND -> GND, SDA -> A4, SCL -> A5
            (check your OLED's pin order on its silkscreen. Some boards are
             GND-VCC-SCL-SDA and some are VCC-GND-SCL-SDA.)

  LIBRARIES (Arduino IDE > Tools > Manage Libraries...)
    - U8g2                     by olikraus
    - RTClib                   by Adafruit  (also install Adafruit BusIO)
    - DHT sensor library       by Adafruit  (also install Adafruit Unified Sensor)

  BOARD: Nano clone with CH340 USB-serial chip (needs the WCH CH340/CH341 driver).
         Tools > Board     > Arduino AVR Boards > Arduino Nano
         Tools > Processor > ATmega328P
         Tools > Port      > the "USB-SERIAL CH340" COM port (COM14 on this PC)
         If the upload fails with "stk500_getsync(): not in sync", the board has
         the old bootloader: choose Processor > "ATmega328P (Old Bootloader)".
         arduino-cli: sketch.yaml sets FQBN arduino:avr:nano:cpu=atmega328, COM14.

  SETTING THE CLOCK
    The DS3231 stores UTC. The sketch converts UTC to Eastern time.
    1) Automatic: if the RTC has lost power (new module or dead battery), the
       clock is set from the sketch's compile time. That assumes your PC's
       clock is set to US Eastern time. Expect it to be ~10-20 s slow.
    2) Manual: open the Serial Monitor at 9600 baud with "Newline" line
       ending and send Eastern local time like this:
           SET 2026-12-14 15:30:00
    3) Forced: set FORCE_SET_TIME to 1, upload, then set it back to 0 and
       upload again. Otherwise the time is reset on every reboot.
  ---------------------------------------------------------------------------
*/

#include <Wire.h>
#include <U8g2lib.h>
#include <RTClib.h>
#include <DHT.h>

// ----------------------------- User settings -------------------------------
#define DHT_PIN          2        // DHT11 module "S" pin
#define DHT_TYPE         DHT11
#define USE_DST          1        // 1 = auto EST/EDT, 0 = always EST (UTC-5)
#define FORCE_SET_TIME   0        // 1 = set RTC from compile time on every boot
#define DEBUG_SERIAL     0        // 1 = print time/readings to Serial each second

const long     EST_OFFSET_SEC   = -5L * 3600L;   // Eastern Standard Time = UTC-5
const uint16_t DHT_INTERVAL_MS  = 2000;          // DHT11 needs >= 1 s between reads
const uint8_t  DHT_MAX_FAILS    = 3;             // show "--" after this many bad reads

// ------------------------------- Hardware ----------------------------------
// GME12864 1.3" boards ship with either an SH1106 or an SSD1306/SSD1315
// controller. If the screen stays blank (or shows noise), flip this setting.
#define OLED_SH1106      0        // 1 = SH1106, 0 = SSD1306 / SSD1315

// Page-buffer mode (_1_) uses only 128 bytes of RAM (Nano has 2 KB).
#if OLED_SH1106
U8G2_SH1106_128X64_NONAME_1_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#else
U8G2_SSD1306_128X64_NONAME_1_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#endif
RTC_DS3231 rtc;
DHT dht(DHT_PIN, DHT_TYPE);

// -------------------------------- State ------------------------------------
float    tempF      = NAN;
float    humidity   = NAN;
uint8_t  dhtFails   = 0;
bool     rtcFound   = false;
uint32_t lastDhtMs  = 0;
uint32_t lastPollMs = 0;
uint8_t  lastSecond = 255;

// ===========================================================================
//  Time zone helpers (US rules: DST starts 2nd Sunday in March at 2:00 local,
//  ends 1st Sunday in November at 2:00 local)
// ===========================================================================

// Day of month of the n-th Sunday of a given month/year.
uint8_t nthSunday(uint16_t year, uint8_t month, uint8_t n) {
  uint8_t dow = DateTime(year, month, 1).dayOfTheWeek();   // 0 = Sunday
  return 1 + (7 - dow) % 7 + (n - 1) * 7;
}

// True if the given UTC moment falls inside US Eastern daylight time.
bool isEasternDst(const DateTime &utc) {
#if USE_DST
  uint16_t y = utc.year();
  // 2:00 EST = 07:00 UTC; 2:00 EDT = 06:00 UTC
  uint32_t dstStart = DateTime(y, 3,  nthSunday(y, 3, 2),  7, 0, 0).unixtime();
  uint32_t dstEnd   = DateTime(y, 11, nthSunday(y, 11, 1), 6, 0, 0).unixtime();
  uint32_t t = utc.unixtime();
  return t >= dstStart && t < dstEnd;
#else
  (void)utc;
  return false;
#endif
}

DateTime utcToEastern(const DateTime &utc, bool &dst) {
  dst = isEasternDst(utc);
  return DateTime(utc.unixtime() + EST_OFFSET_SEC + (dst ? 3600L : 0L));
}

DateTime easternToUtc(const DateTime &local) {
  DateTime utc(local.unixtime() - EST_OFFSET_SEC);          // assume standard time
  DateTime utcIfDst(utc.unixtime() - 3600L);                // assume daylight time
  return isEasternDst(utcIfDst) ? utcIfDst : utc;
}

// ===========================================================================
//  Serial command: SET YYYY-MM-DD HH:MM:SS   (Eastern local time)
// ===========================================================================
void processCommand(char *cmd) {
  int y, mo, d, h, mi, s;
  if (sscanf(cmd, "SET %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) == 6 &&
      y >= 2000 && y <= 2099 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 &&
      h >= 0 && h <= 23 && mi >= 0 && mi <= 59 && s >= 0 && s <= 59) {
    if (!rtcFound) {
      Serial.println(F("RTC not found - check wiring."));
      return;
    }
    rtc.adjust(easternToUtc(DateTime(y, mo, d, h, mi, s)));
    lastSecond = 255;                                        // force redraw
    Serial.println(F("RTC set."));
  } else {
    Serial.println(F("Usage: SET YYYY-MM-DD HH:MM:SS   (24-hour Eastern time)"));
  }
}

void handleSerial() {
  static char buf[32];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      buf[len] = '\0';
      if (len > 0) processCommand(buf);
      len = 0;
    } else if (len < sizeof(buf) - 1) {
      buf[len++] = c;
    }
  }
}

// ===========================================================================
//  Sensor
// ===========================================================================
void readDht() {
  float h = dht.readHumidity();
  float f = dht.readTemperature(true);                      // true = Fahrenheit
  if (isnan(h) || isnan(f)) {
    if (dhtFails < 255) dhtFails++;
    if (dhtFails >= DHT_MAX_FAILS) { tempF = NAN; humidity = NAN; }
    Serial.println(F("DHT11 read failed"));
  } else {
    dhtFails = 0;
    tempF = f;
    humidity = h;
  }
}

// ===========================================================================
//  Display
// ===========================================================================
void drawMessage(const char *line1, const char *line2) {
  u8g2.firstPage();
  do {
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr((128 - u8g2.getStrWidth(line1)) / 2, 28, line1);
    u8g2.drawStr((128 - u8g2.getStrWidth(line2)) / 2, 44, line2);
  } while (u8g2.nextPage());
}

void drawScreen(const DateTime &t, bool dst) {
  static const char DAYS[]   = "SunMonTueWedThuFriSat";
  static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";

  // --- Date line: "Mon, Dec 14 2026"
  char day[4], mon[4];
  memcpy(day, DAYS + 3 * t.dayOfTheWeek(), 3);  day[3] = '\0';
  memcpy(mon, MONTHS + 3 * (t.month() - 1), 3); mon[3] = '\0';
  char dateStr[20];
  snprintf(dateStr, sizeof(dateStr), "%s, %s %d %d", day, mon, t.day(), t.year());
  const char *tz = dst ? "EDT" : "EST";

  // --- Time: "3:45:12" + "PM"
  char timeStr[9];
  snprintf(timeStr, sizeof(timeStr), "%d:%02d:%02d", t.twelveHour(), t.minute(), t.second());
  const char *ampm = t.isPM() ? "PM" : "AM";

  // --- Temperature and humidity
  char tempStr[8];
  char humStr[10];
  if (isnan(tempF)) strcpy(tempStr, "--.-");
  else              dtostrf(tempF, 1, 1, tempStr);
  if (isnan(humidity)) strcpy(humStr, "--% RH");
  else                 snprintf(humStr, sizeof(humStr), "%d%% RH", (int)(humidity + 0.5f));

  // --- Pre-compute widths for centering and right alignment
  u8g2.setFont(u8g2_font_logisoso20_tn);
  uint8_t timeW = u8g2.getStrWidth(timeStr);
  u8g2.setFont(u8g2_font_6x10_tf);
  uint8_t ampmW = u8g2.getStrWidth(ampm);
  uint8_t tzW   = u8g2.getStrWidth(tz);
  u8g2.setFont(u8g2_font_helvB12_tf);
  uint8_t humW  = u8g2.getStrWidth(humStr);
  int timeX = (128 - (timeW + 3 + ampmW)) / 2;

  u8g2.firstPage();
  do {
    // Row 1: date + time zone
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(0, 9, dateStr);
    u8g2.drawStr(128 - tzW, 9, tz);
    u8g2.drawHLine(0, 12, 128);

    // Row 2: large time
    u8g2.setFont(u8g2_font_logisoso20_tn);
    u8g2.drawStr(timeX, 39, timeStr);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(timeX + timeW + 3, 39, ampm);
    u8g2.drawHLine(0, 44, 128);

    // Row 3: temperature (left) and humidity (right)
    u8g2.setFont(u8g2_font_helvB12_tf);
    uint8_t x = u8g2.drawStr(0, 63, tempStr);
    x += u8g2.drawGlyph(x + 1, 63, 0x00B0) + 1;               // degree sign
    u8g2.drawStr(x + 1, 63, "F");
    u8g2.drawStr(128 - humW, 63, humStr);
  } while (u8g2.nextPage());
}

// ===========================================================================
//  Arduino entry points
// ===========================================================================
void setup() {
  Serial.begin(9600);
  Wire.begin();
  u8g2.begin();
  dht.begin();

  drawMessage("Nano Weather Clock", "starting...");

  rtcFound = rtc.begin();
  if (!rtcFound) {
    Serial.println(F("DS3231 not found - check SDA/A4, SCL/A5, power."));
  } else if (FORCE_SET_TIME || rtc.lostPower()) {
    // __DATE__/__TIME__ are the PC's local time at compile time (assumed Eastern).
    rtc.adjust(easternToUtc(DateTime(F(__DATE__), F(__TIME__))));
    Serial.println(F("RTC set from compile time."));
  }

  Serial.println(F("Send 'SET YYYY-MM-DD HH:MM:SS' (Eastern) to set the clock."));
}

void loop() {
  handleSerial();

  uint32_t now = millis();

  if (now - lastDhtMs >= DHT_INTERVAL_MS) {
    lastDhtMs = now;
    readDht();
    lastSecond = 255;                                        // redraw with new values
  }

  if (now - lastPollMs >= 100) {                             // poll the RTC 10x per second
    lastPollMs = now;

    if (!rtcFound) {
      static bool shown = false;
      if (!shown) { drawMessage("RTC not found!", "Check A4/A5 wiring"); shown = true; }
      return;
    }

    DateTime utc = rtc.now();
    if (utc.second() != lastSecond) {
      lastSecond = utc.second();
      bool dst;
      DateTime local = utcToEastern(utc, dst);
#if DEBUG_SERIAL
      char dbg[48];
      snprintf(dbg, sizeof(dbg), "UTC %04d-%02d-%02d %02d:%02d:%02d ", utc.year(), utc.month(),
               utc.day(), utc.hour(), utc.minute(), utc.second());
      Serial.print(dbg); Serial.print(F("T=")); Serial.print(tempF);
      Serial.print(F(" H=")); Serial.print(humidity); Serial.print(F(" draw..."));
#endif
      drawScreen(local, dst);
#if DEBUG_SERIAL
      Serial.println(F("ok"));
#endif
    }
  }
}
