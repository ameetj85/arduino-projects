// 16 x 16 WS2812B LED panel for an Arduino Nano (ATmega328P, 5 V)
//
// Shows an orientation test at power-up, then a digital clock in US Eastern
// time: the time (12-hour) in amber, a red bar that fills up once a minute,
// and the date (month-day) in blue.
//
// The time comes from a DS3231 real-time clock module on A4/A5. Without the
// module the clock starts from the time the sketch was compiled, so it is
// only right just after an upload, and it drifts. To set the time, open the
// Serial Monitor at 9600 baud with "Newline" line ending and send local time:
//     SET 2026-12-26 15:30:00
//
// Change SHOW below to get a round analog clock, the moving message or the
// six effects instead
// (rainbow, plasma, fire, digital rain, large scrolling text and the moving
// message). Each effect runs for EFFECT_SECONDS; a push button on D2 skips
// to the next one.
//
// Libraries (Library Manager): "FastLED" by Daniel Garcia, and "RTClib" by
//          Adafruit (also install its dependency, Adafruit BusIO).
// Board:   Tools > Board > Arduino Nano. Most clone Nanos also need
//          Tools > Processor > "ATmega328P (Old Bootloader)" to upload.
// Wiring:  see wiring.svg and README.md in this folder.

#include <FastLED.h>
#include <RTClib.h>

// ---------------------------------------------------------------- settings --
constexpr uint8_t  DATA_PIN   = 6;    // Nano D6, through a 330 ohm resistor to DIN
constexpr uint8_t  BUTTON_PIN = 2;    // Nano D2, push button to GND (internal pull-up)

constexpr uint8_t  WIDTH    = 16;
constexpr uint8_t  HEIGHT   = 16;
constexpr uint16_t NUM_LEDS = WIDTH * HEIGHT;

// Power. 256 LEDs at full white draw about 15 A, far more than most supplies.
// FastLED dims every frame so the panel never draws more than MAX_MILLIAMPS.
// Keep this at or below about 80 % of your 5 V supply's rating.
constexpr uint8_t  BRIGHTNESS    = 60;    // 0-255; 60 is already bright indoors
constexpr uint32_t MAX_MILLIAMPS = 3000;  // for a 5 V 4 A supply

// What the panel shows after the power-up test.
enum ShowMode : uint8_t {
  SHOW_DIGITAL,  // the time and date in digits
  SHOW_ANALOG,   // a round clock with hands
  SHOW_MESSAGE,  // only the moving message (ART)
  SHOW_EFFECTS,  // cycle through all six effects
};
constexpr ShowMode SHOW = SHOW_DIGITAL;
constexpr bool SHOW_ANY_CLOCK = SHOW == SHOW_DIGITAL || SHOW == SHOW_ANALOG;

// Time zone. The DS3231 keeps UTC; the clock shows local time.
constexpr int32_t STD_OFFSET_SEC = -5 * 3600L;  // Eastern standard time
constexpr bool    USE_DST        = true;        // US daylight saving rules

constexpr uint8_t EFFECT_SECONDS = 20;

// The message for the large scrolling-text effect. The trailing spaces are
// the gap before it repeats. The font has capitals only, so lower-case
// letters are shown as capitals.
const char MESSAGE[] PROGMEM = "I LOVE YOU LOLO   ";

// The message drawn to fit the whole 16 x 16 panel, for the moving-message
// effect. Each string is one row of LEDs, top to bottom; each character is
// one LED, left to right. '.' is off; a digit 1-4 is lit, and each digit
// gets its own color (here, one per word).
const char ART[16][17] PROGMEM = {
  "1..2..222.2.2.22",
  "1..2..2.2.2.2.2.",
  "1..2..2.2.2.2.22",
  "1..2..2.2.2.2.2.",
  "1..22.222..2..22",
  "................",
  "..3.3.333.3.3...",
  "..3.3.3.3.3.3...",
  "...3..3.3.3.3...",
  "...3..3.3.3.3...",
  "...3..333.333...",
  ".4..444.4..444..",
  ".4..4.4.4..4.4..",
  ".4..4.4.4..4.4..",
  ".4..4.4.4..4.4..",
  ".44.444.44.444..",
};

constexpr uint16_t ART_PAUSE_MS = 1500;  // how long the whole message rests
constexpr uint8_t  ART_GAP      = 4;     // blank pixels between copies

// Panel layout. Most 16 x 16 panels are wired in a zigzag ("serpentine"):
// the strip runs along row 0, turns, and runs back along row 1. If the
// power-up test pattern looks wrong, change these (see README.md).
constexpr bool SERPENTINE   = true;   // false: every row runs the same way
constexpr bool COLUMN_MAJOR = false;  // true: strip runs up/down, not across
constexpr bool FLIP_X       = true;   // mirror left <-> right
constexpr bool FLIP_Y       = false;  // mirror top <-> bottom

// ------------------------------------------------------------------ state --
CRGB leds[NUM_LEDS];

// Map an (x, y) screen position to an LED index. (0, 0) is the top-left.
uint16_t XY(uint8_t x, uint8_t y) {
  if (FLIP_X) x = WIDTH - 1 - x;
  if (FLIP_Y) y = HEIGHT - 1 - y;
  if (COLUMN_MAJOR) { uint8_t t = x; x = y; y = t; }  // panel is square
  if (SERPENTINE && (y & 1)) x = WIDTH - 1 - x;
  return (uint16_t)y * WIDTH + x;
}

// Set a pixel, ignoring positions outside the panel.
void setPixel(int16_t x, int16_t y, const CRGB &c) {
  if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT) leds[XY(x, y)] = c;
}

// ------------------------------------------------------------------- font --
// Classic 5 x 7 font, ASCII 32 (space) to 90 (Z). One byte per column,
// bit 0 = top row. Lower-case letters are drawn as capitals.
const uint8_t FONT[][5] PROGMEM = {
  {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, // space !
  {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14}, // " #
  {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, // $ %
  {0x36,0x49,0x56,0x20,0x50}, {0x00,0x00,0x07,0x00,0x00}, // & '
  {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, // ( )
  {0x2A,0x1C,0x7F,0x1C,0x2A}, {0x08,0x08,0x3E,0x08,0x08}, // * +
  {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, // , -
  {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02}, // . /
  {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, // 0 1
  {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31}, // 2 3
  {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, // 4 5
  {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03}, // 6 7
  {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, // 8 9
  {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00}, // : ;
  {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, // < =
  {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06}, // > ?
  {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, // @ A
  {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22}, // B C
  {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, // D E
  {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A}, // F G
  {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, // H I
  {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, // J K
  {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, // L M
  {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E}, // N O
  {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, // P Q
  {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31}, // R S
  {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, // T U
  {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, // V W
  {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, // X Y
  {0x61,0x51,0x49,0x45,0x43},                             // Z
};

constexpr uint8_t SCALE      = 2;                // draw each font pixel 2 x 2
constexpr uint8_t CHAR_PITCH = (5 + 1) * SCALE;  // glyph plus one blank column

void drawChar(char c, int16_t x0, int16_t y0, const CRGB &color) {
  if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
  if (c < ' ' || c > 'Z') c = '?';
  for (uint8_t col = 0; col < 5; col++) {
    uint8_t bits = pgm_read_byte(&FONT[c - ' '][col]);
    for (uint8_t row = 0; row < 7; row++) {
      if (!(bits & (1 << row))) continue;
      for (uint8_t dy = 0; dy < SCALE; dy++)
        for (uint8_t dx = 0; dx < SCALE; dx++)
          setPixel(x0 + col * SCALE + dx, y0 + row * SCALE + dy, color);
    }
  }
}

// ---------------------------------------------------------------- effects --
// Each effect draws one frame. FRAME_MS below sets how often it is called.

// Power-up check: a white top row, red top-left, green top-right and
// blue bottom-left corner. See README.md if it does not look like that.
void orientationTest() {
  FastLED.clear();
  for (uint8_t x = 0; x < WIDTH; x++) setPixel(x, 0, CRGB(40, 40, 40));
  setPixel(0, 0, CRGB::Red);
  setPixel(WIDTH - 1, 0, CRGB::Green);
  setPixel(0, HEIGHT - 1, CRGB::Blue);
}

void rainbow() {
  static uint8_t hue = 0;
  hue += 2;
  for (uint8_t y = 0; y < HEIGHT; y++)
    for (uint8_t x = 0; x < WIDTH; x++)
      leds[XY(x, y)] = CHSV(hue + (x + y) * 8, 255, 255);
}

void plasma() {
  uint16_t t = millis() / 12;
  for (uint8_t y = 0; y < HEIGHT; y++) {
    for (uint8_t x = 0; x < WIDTH; x++) {
      uint16_t v = sin8(x * 18 + t)
                 + sin8(y * 22 - t / 2)
                 + sin8((x + y) * 12 + t / 3)
                 + sin8(sqrt16((x - 8) * (x - 8) + (y - 8) * (y - 8)) * 32 - t);
      leds[XY(x, y)] = ColorFromPalette(RainbowColors_p, v / 4 + t / 4);
    }
  }
}

// Fire2012 by Mark Kriegsman, one flame per column. heat[x][0] is the bottom.
void fire() {
  constexpr uint8_t COOLING  = 70;   // higher = shorter flames
  constexpr uint8_t SPARKING = 130;  // higher = more vigorous fire
  static uint8_t heat[WIDTH][HEIGHT];

  for (uint8_t x = 0; x < WIDTH; x++) {
    for (uint8_t k = 0; k < HEIGHT; k++)
      heat[x][k] = qsub8(heat[x][k], random8(0, (COOLING * 10) / HEIGHT + 2));
    for (uint8_t k = HEIGHT - 1; k >= 2; k--)
      heat[x][k] = ((uint16_t)heat[x][k - 1] + 2 * heat[x][k - 2]) / 3;
    if (random8() < SPARKING) {
      uint8_t k = random8(3);
      heat[x][k] = qadd8(heat[x][k], random8(160, 255));
    }
    for (uint8_t k = 0; k < HEIGHT; k++)
      leds[XY(x, HEIGHT - 1 - k)] = HeatColor(heat[x][k]);
  }
}

// Green "digital rain": new drops start on the top row, everything moves down.
void digitalRain() {
  for (uint8_t y = HEIGHT - 1; y > 0; y--)
    for (uint8_t x = 0; x < WIDTH; x++)
      leds[XY(x, y)] = leds[XY(x, y - 1)];
  for (uint8_t x = 0; x < WIDTH; x++) {
    CRGB &top = leds[XY(x, 0)];
    if (random8() < 18) top = CRGB(150, 255, 150);  // bright head of a drop
    else                top.nscale8(170);           // fading tail
    if (top.g < 30) top = CRGB::Black;
  }
}

// Scrolls MESSAGE right to left in an endless loop: as the end of the
// message leaves the left edge, its start is already coming in on the right.
// Each letter has its own color, and all the colors slowly cycle.
void scrollText() {
  static int16_t offset = WIDTH;   // x position of the first letter
  static uint8_t hue    = 0;       // rotates the colors over time
  const int16_t len   = strlen_P(MESSAGE);
  const int16_t total = len * CHAR_PITCH;  // width of one copy of the message
  const int16_t y0    = (HEIGHT - 7 * SCALE) / 2;

  FastLED.clear();
  // Draw the message twice, end to end, so the loop has no blank gap.
  for (int16_t copy = 0; copy < 2; copy++) {
    for (int16_t i = 0; i < len; i++) {
      int16_t x = offset + copy * total + i * CHAR_PITCH;
      if (x <= -CHAR_PITCH || x >= WIDTH) continue;  // off screen
      drawChar(pgm_read_byte(&MESSAGE[i]), x, y0, CHSV(hue + i * 40, 255, 255));
    }
  }
  hue += 2;
  if (--offset <= -total) offset += total;  // wrap seamlessly
}

// The ART message, repeated like tiles every ART_TILE pixels across and down,
// so a new copy is always following the one leaving the screen. (ox, oy)
// shifts the tiles; at (0, 0) one copy fills the screen exactly.
constexpr uint8_t ART_TILE = WIDTH + ART_GAP;

void drawArt(uint8_t ox, uint8_t oy, uint8_t hue) {
  FastLED.clear();
  for (uint8_t y = 0; y < HEIGHT; y++) {
    uint8_t ay = (y + ART_TILE - oy) % ART_TILE;
    if (ay >= HEIGHT) continue;                       // gap between copies
    for (uint8_t x = 0; x < WIDTH; x++) {
      uint8_t ax = (x + ART_TILE - ox) % ART_TILE;
      if (ax >= WIDTH) continue;
      char c = pgm_read_byte(&ART[ay][ax]);
      if (c >= '1' && c <= '9') leds[XY(x, y)] = CHSV(hue + (c - '1') * 56, 255, 255);
    }
  }
}

// Shows the whole message for ART_PAUSE_MS, then moves it one full tile in a
// random direction, one pixel per frame, so the next copy ends up exactly on
// screen. Then it pauses again and picks a new direction.
void wanderMessage() {
  static const int8_t DIRS[8][2] = {
    { -1,  0 }, { 1,  0 },   // left, right
    {  0, -1 }, { 0,  1 },   // up, down
    { -1, -1 }, { 1, -1 },   // diagonals
    { -1,  1 }, { 1,  1 },
  };
  static uint8_t  ox = 0, oy = 0, dir = 0, stepsLeft = 0, hue = 0;
  static uint32_t pauseStart = 0;
  static bool     paused = false;

  hue++;                                              // colors keep cycling
  if (stepsLeft == 0) {                               // message is whole
    if (!paused) { paused = true; pauseStart = millis(); }
    else if (millis() - pauseStart >= ART_PAUSE_MS) {
      uint8_t d;
      do { d = random8(8); } while (d == dir);       // a new direction
      dir = d;
      stepsLeft = ART_TILE;
      paused = false;
    }
  } else {
    ox = (ox + ART_TILE + DIRS[dir][0]) % ART_TILE;
    oy = (oy + ART_TILE + DIRS[dir][1]) % ART_TILE;
    stepsLeft--;
  }
  drawArt(ox, oy, hue);
}

typedef void (*Effect)();
const Effect   EFFECTS[]  = { rainbow, plasma, fire, digitalRain, scrollText, wanderMessage };
const uint8_t  FRAME_MS[] = { 20,      20,     30,   70,          60,         70 };
constexpr uint8_t NUM_EFFECTS = sizeof(EFFECTS) / sizeof(EFFECTS[0]);

// ------------------------------------------------------------------ clock --
RTC_DS3231 rtc;                // battery-backed module on A4 (SDA), A5 (SCL)
RTC_Millis softClock;          // fallback that counts millis()
bool       rtcFound = false;
uint8_t    lastSecond = 255;   // 255 forces a redraw

// Day of the month of the n-th Sunday.
uint8_t nthSunday(uint16_t year, uint8_t month, uint8_t n) {
  uint8_t dow = DateTime(year, month, 1).dayOfTheWeek();  // 0 = Sunday
  return 1 + (7 - dow) % 7 + (n - 1) * 7;
}

// US rules: DST runs from the 2nd Sunday in March to the 1st Sunday in
// November, changing at 2:00 local time.
bool isDst(const DateTime &utc) {
  if (!USE_DST) return false;
  uint16_t y = utc.year();
  uint32_t t = utc.unixtime();
  uint32_t start = DateTime(y, 3, nthSunday(y, 3, 2), 2, 0, 0).unixtime()
                 - STD_OFFSET_SEC;
  uint32_t end   = DateTime(y, 11, nthSunday(y, 11, 1), 1, 0, 0).unixtime()
                 - STD_OFFSET_SEC;   // 2:00 daylight time is 1:00 standard
  return t >= start && t < end;
}

DateTime utcToLocal(const DateTime &utc) {
  return DateTime(utc.unixtime() + STD_OFFSET_SEC + (isDst(utc) ? 3600L : 0L));
}

DateTime localToUtc(const DateTime &local) {
  DateTime utc(local.unixtime() - STD_OFFSET_SEC);  // assume standard time
  DateTime utcIfDst(utc.unixtime() - 3600L);        // assume daylight time
  return isDst(utcIfDst) ? utcIfDst : utc;
}

void setClock(const DateTime &local) {
  DateTime utc = localToUtc(local);
  if (rtcFound) rtc.adjust(utc);
  else          softClock.adjust(utc);
  lastSecond = 255;
}

// Handles "SET YYYY-MM-DD HH:MM:SS" (24-hour local time) from the Serial Monitor.
void handleSerial() {
  static char    buf[32];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (len < sizeof(buf) - 1) buf[len++] = c;
      continue;
    }
    if (len == 0) continue;
    buf[len] = '\0';
    len = 0;
    int y, mo, d, h, mi, s;
    if (sscanf_P(buf, PSTR("SET %d-%d-%d %d:%d:%d"), &y, &mo, &d, &h, &mi, &s) == 6 &&
        y >= 2000 && y <= 2099 && h >= 0 && h <= 23 && mi >= 0 && mi <= 59 &&
        s >= 0 && s <= 59 && DateTime(y, mo, d, h, mi, s).isValid()) {
      setClock(DateTime(y, mo, d, h, mi, s));
      Serial.println(F("Clock set."));
    } else {
      Serial.println(F("Usage: SET YYYY-MM-DD HH:MM:SS   (24-hour local time)"));
    }
  }
}

void clockSetup() {
  Serial.begin(9600);
  DateTime compiled(F(__DATE__), F(__TIME__));  // the computer's local time
  rtcFound = rtc.begin();
  if (!rtcFound) {
    softClock.begin(localToUtc(compiled));
    Serial.println(F("No DS3231 found: starting from the compile time."));
  } else if (rtc.lostPower()) {
    setClock(compiled);
    Serial.println(F("DS3231 had lost power: set from the compile time."));
  }
  Serial.println(F("Send SET YYYY-MM-DD HH:MM:SS to set the clock."));
}

// The analog clock is 15 pixels across, so it has a true center pixel and its hands
// can be one pixel wide. The right column and bottom row stay dark.
constexpr uint8_t CENTER = 7;

const CRGB HOUR_COLOR   (255, 120, 10);
const CRGB MINUTE_COLOR (40, 150, 190);
const CRGB SECOND_COLOR (255, 20, 20);
const CRGB QUARTER_COLOR(150, 110, 50);  // dots at 12, 3, 6 and 9
const CRGB MARK_COLOR   (26, 26, 60);    // the other hour dots
const CRGB HUB_COLOR    (200, 200, 200);

// Draws a line one pixel wide from the center. turn is 0-1 clockwise from
// 12 o'clock.
void drawHand(float turn, float length, const CRGB &color) {
  float ux = sin(turn * TWO_PI), uy = -cos(turn * TWO_PI);
  float longest = max(fabs(ux), fabs(uy));
  uint8_t steps = lround(length * longest);
  for (uint8_t i = 1; i <= steps; i++)
    setPixel(CENTER + lround(i * ux / longest), CENTER + lround(i * uy / longest),
             color);
}

// Draws a dot on the edge of the clock.
void drawEdgeDot(float turn, const CRGB &color) {
  setPixel(CENTER + lround(7 * sin(turn * TWO_PI)),
           CENTER - lround(7 * cos(turn * TWO_PI)), color);
}

// Twelve hour dots, with 12, 3, 6 and 9 in a warmer, brighter color.
void drawFace() {
  FastLED.clear();
  for (uint8_t h = 0; h < 12; h++)
    drawEdgeDot(h / 12.0f, h % 3 == 0 ? QUARTER_COLOR : MARK_COLOR);
}

void drawAnalog(const DateTime &t) {
  float minutes = t.minute() + t.second() / 60.0f;
  float hours   = t.hour() % 12 + minutes / 60.0f;
  drawFace();
  drawEdgeDot(t.second() / 60.0f, SECOND_COLOR);
  drawHand(minutes / 60, 5.4f, MINUTE_COLOR);
  drawHand(hours / 12,   3.4f, HOUR_COLOR);
  setPixel(CENTER, CENTER, HUB_COLOR);
}

const CRGB TIME_COLOR    (255, 120, 10);
const CRGB DATE_COLOR    (40, 150, 190);
const CRGB COLON_COLOR   (120, 56, 5);
const CRGB DASH_COLOR    (20, 75, 95);
const CRGB BAR_COLOR     (200, 16, 16);
const CRGB BAR_BACK_COLOR(24, 5, 5);

// Digits 0-9, 3 x 5 pixels. One value per row, top to bottom; bit 2 = left.
// 1 is a plain bar, to match the one-pixel-wide leading 1 in drawPair().
const uint8_t DIGITS[10][5] PROGMEM = {
  {7, 5, 5, 5, 7}, {2, 2, 2, 2, 2}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
  {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
  {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7},
};

// Draws a digit 5 pixels high, or 7 if tall (rows 1 and 3 are doubled).
void drawDigit(uint8_t digit, uint8_t x0, uint8_t y0, bool tall, const CRGB &color) {
  for (uint8_t y = 0; y < (tall ? 7 : 5); y++) {
    uint8_t row  = tall ? (y * 2 + 1) / 3 : y;  // 0 1 1 2 3 3 4
    uint8_t bits = pgm_read_byte(&DIGITS[digit][row]);
    for (uint8_t x = 0; x < 3; x++)
      if (bits & (4 >> x)) setPixel(x0 + x, y0 + y, color);
  }
}

// The digital clock is 15 columns wide. LEFT is its first column: 0 or 1.
constexpr uint8_t LEFT = 1;

// Draws two numbers across those 15 columns, with a gap for a separator. The first is at most 12, so its leading 1 is one pixel wide.
void drawPair(uint8_t first, uint8_t second, uint8_t y0, bool tall, const CRGB &color) {
  if (first >= 10)
    for (uint8_t y = 0; y < (tall ? 7 : 5); y++) setPixel(LEFT, y0 + y, color);
  drawDigit(first % 10,  LEFT + 2,  y0, tall, color);
  drawDigit(second / 10, LEFT + 8,  y0, tall, color);
  drawDigit(second % 10, LEFT + 12, y0, tall, color);
}

void drawDigital(const DateTime &t) {
  FastLED.clear();
  uint8_t hour = t.hour() % 12;
  drawPair(hour ? hour : 12, t.minute(), 0, true, TIME_COLOR);
  if (t.second() % 2 == 0) {  // the colon blinks
    setPixel(LEFT + 6, 2, COLON_COLOR);
    setPixel(LEFT + 6, 4, COLON_COLOR);
  }
  // Seconds bar: one more pixel every 4 seconds.
  for (uint8_t x = 0; x < 15; x++)
    setPixel(LEFT + x, 8, x <= t.second() / 4 ? BAR_COLOR : BAR_BACK_COLOR);

  drawPair(t.month(), t.day(), 11, false, DATE_COLOR);
  setPixel(LEFT + 6, 13, DASH_COLOR);
}

// Redraws the clock once per second.
void clockLoop() {
  static uint32_t lastPoll = 0;
  handleSerial();
  if (millis() - lastPoll < 50) return;
  lastPoll = millis();

  DateTime utc = rtcFound ? rtc.now() : softClock.now();
  if (utc.second() == lastSecond) return;
  lastSecond = utc.second();

  DateTime t = utcToLocal(utc);
  if (SHOW == SHOW_DIGITAL) drawDigital(t);
  else                      drawAnalog(t);
  FastLED.show();
}

// ------------------------------------------------------------ main code --
uint8_t  current     = 0;
uint32_t effectStart = 0;
uint32_t lastFrame   = 0;

void nextEffect() {
  current = (current + 1) % NUM_EFFECTS;
  effectStart = millis();
  FastLED.clear();
}

// True once per press, after the button has been held steady for 30 ms.
bool buttonPressed() {
  static bool     stable = HIGH, lastRead = HIGH;
  static uint32_t changedAt = 0;
  bool reading = digitalRead(BUTTON_PIN);
  if (reading != lastRead) { lastRead = reading; changedAt = millis(); }
  if (millis() - changedAt > 30 && reading != stable) {
    stable = reading;
    return stable == LOW;
  }
  return false;
}

void setup() {
  delay(500);  // let the LED supply settle before sending data
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  FastLED.addLeds<WS2812B, DATA_PIN, GRB>(leds, NUM_LEDS)
         .setCorrection(TypicalLEDStrip);
  FastLED.setMaxPowerInVoltsAndMilliamps(5, MAX_MILLIAMPS);
  FastLED.setBrightness(BRIGHTNESS);
  random16_add_entropy(analogRead(A0));  // A0 is left unconnected

  orientationTest();
  FastLED.show();
  delay(4000);

  effectStart = millis();
  FastLED.clear();
  if (SHOW_ANY_CLOCK) clockSetup();
  if (SHOW == SHOW_MESSAGE) {
    for (uint8_t i = 0; i < NUM_EFFECTS; i++)  // start on the moving message
      if (EFFECTS[i] == wanderMessage) current = i;
  }
}

void loop() {
  if (SHOW_ANY_CLOCK) { clockLoop(); return; }

  uint32_t now = millis();

  if (SHOW == SHOW_EFFECTS &&
      (buttonPressed() || now - effectStart >= EFFECT_SECONDS * 1000UL)) {
    nextEffect();
  }

  if (now - lastFrame >= FRAME_MS[current]) {
    lastFrame = now;
    EFFECTS[current]();
    FastLED.show();
  }
}
