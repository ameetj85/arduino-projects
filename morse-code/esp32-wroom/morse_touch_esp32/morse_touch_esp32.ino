/*
 * Morse node (touchscreen) - ESP-WROOM-32 30-pin DevKit + 2.8" 240x320 SPI TFT (ILI9341 + XPT2046 touch)
 *
 * Flash this to a node with a touchscreen. It talks to the OLED version too
 * (same ESP-NOW packet). Each node can:
 *   - type on the on-screen keyboard    (shown as text + Morse, sent over ESP-NOW)
 *   - key Morse with a push button      (decoded, shown, sent over ESP-NOW)
 *   - accept text on the serial port    (shown, sent over ESP-NOW)
 *   - receive messages over ESP-NOW     (shown, played on LED + buzzer)
 *
 * Wiring (see TOUCHSCREEN.md):
 *   TFT SCK + T_CLK -> GPIO18   TFT SDI(MOSI) + T_DIN -> GPIO23   T_DO -> GPIO19
 *   TFT CS -> GPIO17 (TX2)   DC -> GPIO16 (RX2)   RESET -> GPIO4   T_CS -> GPIO21
 *   TFT VCC + LED -> 3V3   GND -> GND   (TFT SDO/MISO and T_IRQ not connected)
 *   Button -> GPIO25 (to GND)   LED -> GPIO26 via 330 ohm   Buzzer driver -> GPIO27 via 1k
 *
 * Touch calibration runs on first boot. To redo it, hold the button while
 * powering up, or type /cal in the serial monitor.
 *
 * Libraries: Adafruit ILI9341, Adafruit GFX, Adafruit BusIO, XPT2046_Touchscreen.
 * Board:     "ESP32 Dev Module" or "DOIT ESP32 DEVKIT V1" (Espressif esp32 package).
 */

#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_now.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

// Declared before everything else so Arduino's auto-generated prototypes see them.
enum PlayMode { MODE_IDLE, MODE_TX, MODE_RX };
enum KeyType  { K_CHAR, K_PAGE, K_SPACE, K_DEL, K_SEND };
struct Key      { int16_t x, y, w; KeyType type; char ch; };
struct TouchCal { bool swapXY; int16_t x0, x1, y0, y1; };

// ---------------------------------------------------------------- pins
#define BTN_PIN        25
#define LED_PIN        26
#define BUZ_PIN        27
#define TFT_CS         17        // labelled TX2
#define TFT_DC         16        // labelled RX2
#define TFT_RST        4
#define TOUCH_CS       21
static void spiBegin() { SPI.begin(18, 19, 23); }   // SCK, MISO, MOSI

// ---------------------------------------------------------------- config
#define UNIT_MS        120       // one Morse "dit" (~10 WPM)
#define DEBOUNCE_MS    20
#define BACKSPACE_MS   1000      // button held this long = delete last char
#define SEND_IDLE_MS   3000      // idle after button keying -> send message
#define TONE_HZ        700
#define SCREEN_ROTATION 1        // landscape; use 3 if the picture is upside down

#define MAX_MSG        100
#define RX_QUEUE       4
#define PKT_MAGIC      0xA7

// ---------------------------------------------------------------- screen layout (320x240)
#define SCR_W          320
#define LOG_ROWS       3         // text size 2, from y = 19
#define COLS           26
#define MORSE_COLS     52        // text size 1, two rows from y = 75
#define MORSE_VIEW     (MORSE_COLS * 2)
#define COMPOSE_Y      95
#define KEYS_Y         115
#define KEY_H          25
#define MAX_KEYS       48

// ---------------------------------------------------------------- morse table
struct MorseEntry { char ch; const char* code; };
static const MorseEntry MORSE[] = {
  {'A', ".-"},   {'B', "-..."}, {'C', "-.-."}, {'D', "-.."},  {'E', "."},
  {'F', "..-."}, {'G', "--."},  {'H', "...."}, {'I', ".."},   {'J', ".---"},
  {'K', "-.-"},  {'L', ".-.."}, {'M', "--"},   {'N', "-."},   {'O', "---"},
  {'P', ".--."}, {'Q', "--.-"}, {'R', ".-."},  {'S', "..."},  {'T', "-"},
  {'U', "..-"},  {'V', "...-"}, {'W', ".--"},  {'X', "-..-"}, {'Y', "-.--"},
  {'Z', "--.."},
  {'0', "-----"}, {'1', ".----"}, {'2', "..---"}, {'3', "...--"}, {'4', "....-"},
  {'5', "....."}, {'6', "-...."}, {'7', "--..."}, {'8', "---.."}, {'9', "----."},
  {'.', ".-.-.-"}, {',', "--..--"}, {'?', "..--.."}, {'\'', ".----."},
  {'!', "-.-.--"}, {'/', "-..-."},  {'(', "-.--."},  {')', "-.--.-"},
  {'&', ".-..."},  {':', "---..."}, {';', "-.-.-."}, {'=', "-...-"},
  {'+', ".-.-."},  {'-', "-....-"}, {'"', ".-..-."}, {'@', ".--.-."}
};
static const size_t MORSE_COUNT = sizeof(MORSE) / sizeof(MORSE[0]);

static const char* encodeChar(char c) {
  for (size_t i = 0; i < MORSE_COUNT; i++)
    if (MORSE[i].ch == c) return MORSE[i].code;
  return nullptr;
}

static char decodeSymbol(const String& s) {
  for (size_t i = 0; i < MORSE_COUNT; i++)
    if (s.equals(MORSE[i].code)) return MORSE[i].ch;
  return '?';
}

// text -> '.', '-', ' ' (letter gap), '/' (word gap)
static String toSequence(const String& text) {
  String seq;
  for (size_t i = 0; i < text.length(); i++) {
    char c = text[i];
    if (c == ' ') { seq += '/'; continue; }
    const char* code = encodeChar(c);
    if (!code) continue;
    seq += code;
    seq += ' ';
  }
  return seq;
}

// ---------------------------------------------------------------- globals
Adafruit_ILI9341 tft(&SPI, TFT_DC, TFT_CS, TFT_RST);
XPT2046_Touchscreen touch(TOUCH_CS);
Preferences prefs;
TouchCal cal = {false, 350, 3750, 350, 3750};   // rough defaults until calibrated

// which parts of the screen need redrawing
bool dirtyStatus = true, dirtyLog = true, dirtyMorse = true, dirtyCompose = true;

static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

struct __attribute__((packed)) Packet {
  uint8_t magic;
  uint8_t len;
  char    text[MAX_MSG];
};

// RX queue (filled from the ESP-NOW callback, drained in loop())
struct RxItem { char text[MAX_MSG + 1]; };
volatile uint8_t rxHead = 0, rxTail = 0;
RxItem rxQueue[RX_QUEUE];

// display log
String logRows[LOG_ROWS];

// keying / typing state
String   symBuf;          // current dits/dahs from the button, e.g. ".-"
String   txBuf;           // characters waiting to be sent
bool     btnStable = false, btnLastRaw = false;
uint32_t btnChangeAt = 0, pressStart = 0, lastActivity = 0;
bool     activity = false;   // true while a button-keyed message is waiting to auto-send

// on-screen keyboard
Key      keys[MAX_KEYS];
int      keyCount = 0;
bool     symbolPage = false;
int      heldKey = -1;
bool     touchDown = false;
uint32_t touchSeenAt = 0, touchStartAt = 0;

// Morse player (non-blocking). playSeq is kept after playing so it stays on screen.
PlayMode playMode = MODE_IDLE;
String   playSeq;
size_t   playPos = 0;
uint8_t  playPhase = 0;      // 0 = next element, 1 = key down, 2 = after key up
uint32_t playUntil = 0;
bool     playing = false;

// ---------------------------------------------------------------- output helpers
static void keyOn()  { digitalWrite(LED_PIN, HIGH); tone(BUZ_PIN, TONE_HZ); }
static void keyOff() { digitalWrite(LED_PIN, LOW);  noTone(BUZ_PIN); }

// ---------------------------------------------------------------- display
// Print text padded to a fixed width with a background colour (no flicker).
static void printField(int x, int y, uint8_t size, uint16_t fg, uint16_t bg,
                       String s, int width) {
  while ((int)s.length() < width) s += ' ';
  tft.setTextSize(size);
  tft.setTextColor(fg, bg);
  tft.setCursor(x, y);
  tft.print(s.substring(0, width));
}

static void addLog(char prefix, const String& text) {
  const size_t w = COLS - 2;
  for (size_t i = 0; i < text.length() || i == 0; i += w) {
    String row = String(i == 0 ? prefix : ' ') + " " + text.substring(i, i + w);
    for (int r = 0; r < LOG_ROWS - 1; r++) logRows[r] = logRows[r + 1];
    logRows[LOG_ROWS - 1] = row;
    if (text.length() == 0) break;
  }
  dirtyLog = true;
}

static void drawStatus() {
  printField(4, 1, 2, ILI9341_BLACK, ILI9341_WHITE,
             playMode == MODE_TX ? "TX" : playMode == MODE_RX ? "RX" : "IDLE", 4);
  String sym = symBuf;
  while (sym.length() < 8) sym = " " + sym;
  printField(SCR_W - 8 * 12 - 4, 1, 2, ILI9341_BLACK, ILI9341_WHITE, sym, 8);
}

static void drawLog() {
  for (int r = 0; r < LOG_ROWS; r++) {
    uint16_t colour = logRows[r].startsWith("<") ? ILI9341_CYAN : ILI9341_WHITE;
    printField(4, 19 + 18 * r, 2, colour, ILI9341_BLACK, logRows[r], COLS);
  }
}

// One element of the Morse view: green once played, grey while still to come.
static void drawMorseCell(size_t idx) {
  size_t cell = idx % MORSE_VIEW;
  char c = idx < playSeq.length() ? playSeq[idx] : ' ';
  uint16_t colour = idx < playPos ? ILI9341_GREEN : ILI9341_DARKGREY;
  tft.drawChar(4 + 6 * (cell % MORSE_COLS), 75 + 10 * (cell / MORSE_COLS),
               c, colour, ILI9341_BLACK, 1);
}

static void drawMorse() {
  size_t page = (playPos ? playPos - 1 : 0) / MORSE_VIEW;
  for (size_t i = 0; i < MORSE_VIEW; i++) drawMorseCell(page * MORSE_VIEW + i);
}

static void drawCompose() {
  String c = "> " + txBuf + "_";
  if (c.length() > COLS) c = "> ..." + c.substring(c.length() - (COLS - 5));
  printField(4, COMPOSE_Y + 2, 2, ILI9341_YELLOW, ILI9341_NAVY, c, COLS);
}

static void updateScreen() {
  if (dirtyStatus)  { dirtyStatus = false;  drawStatus(); }
  if (dirtyLog)     { dirtyLog = false;     drawLog(); }
  if (dirtyMorse)   { dirtyMorse = false;   drawMorse(); }
  if (dirtyCompose) { dirtyCompose = false; drawCompose(); }
}

// ---------------------------------------------------------------- keyboard
static void addKey(int x, int row, int w, KeyType type, char ch) {
  if (keyCount >= MAX_KEYS) return;
  keys[keyCount++] = {(int16_t)x, (int16_t)(KEYS_Y + row * KEY_H), (int16_t)w, type, ch};
}

static void buildKeys() {
  static const char* LETTERS[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL?", "ZXCVBNM,./"};
  static const char* SYMBOLS[4] = {"1234567890", ".,?!:;'\"-/", "()&=+@", ""};
  const char* const* rows = symbolPage ? SYMBOLS : LETTERS;
  keyCount = 0;
  for (int r = 0; r < 4; r++) {
    int n = strlen(rows[r]);
    int x = (SCR_W - n * 32) / 2;
    for (int i = 0; i < n; i++) addKey(x + 32 * i, r, 32, K_CHAR, rows[r][i]);
  }
  addKey(0,   4, 56,  K_PAGE,  0);
  addKey(56,  4, 120, K_SPACE, ' ');
  addKey(176, 4, 64,  K_DEL,   0);
  addKey(240, 4, 80,  K_SEND,  0);
}

static void drawKey(int i, bool pressed) {
  const Key& k = keys[i];
  uint16_t bg = pressed ? ILI9341_ORANGE
              : k.type == K_SEND ? ILI9341_DARKGREEN
              : k.type == K_CHAR ? ILI9341_DARKGREY : ILI9341_NAVY;
  tft.fillRoundRect(k.x + 1, k.y + 1, k.w - 2, KEY_H - 2, 4, bg);
  String label = k.type == K_PAGE  ? (symbolPage ? "ABC" : "SYM")
               : k.type == K_SPACE ? "SPACE"
               : k.type == K_DEL   ? "DEL"
               : k.type == K_SEND  ? "SEND" : String(k.ch);
  tft.setTextSize(2);
  tft.setTextColor(ILI9341_WHITE);
  tft.setCursor(k.x + (k.w - 12 * (int)label.length()) / 2 + 1, k.y + 5);
  tft.print(label);
}

static void drawKeyboard() {
  tft.fillRect(0, KEYS_Y, SCR_W, 240 - KEYS_Y, ILI9341_BLACK);
  buildKeys();
  for (int i = 0; i < keyCount; i++) drawKey(i, false);
}

static void redrawAll() {
  tft.fillScreen(ILI9341_BLACK);
  tft.fillRect(0, 0, SCR_W, 17, ILI9341_WHITE);
  tft.fillRect(0, COMPOSE_Y, SCR_W, 19, ILI9341_NAVY);
  drawKeyboard();
  dirtyStatus = dirtyLog = dirtyMorse = dirtyCompose = true;
}

// ---------------------------------------------------------------- touch calibration
static bool waitForTap(int sx, int sy, long& rx, long& ry) {
  tft.fillScreen(ILI9341_BLACK);
  printField(40, 110, 2, ILI9341_WHITE, ILI9341_BLACK, "Touch the cross", 15);
  tft.drawFastHLine(sx - 10, sy, 21, ILI9341_YELLOW);
  tft.drawFastVLine(sx, sy - 10, 21, ILI9341_YELLOW);

  uint32_t start = millis();
  while (touch.touched()) {                        // wait for any old touch to lift
    if (millis() - start > 30000) return false;
    delay(10);
  }
  delay(200);
  while (millis() - start <= 30000) {
    if (!touch.touched()) { delay(10); continue; }
    delay(30);                                     // let the contact settle
    long sumX = 0, sumY = 0;
    int n = 0;
    while (n < 16 && touch.touched()) {
      TS_Point p = touch.getPoint();
      sumX += p.x;
      sumY += p.y;
      n++;
      delay(5);
    }
    if (n < 8) continue;                           // too brief: try again
    rx = sumX / n;
    ry = sumY / n;
    return true;
  }
  return false;                                    // nobody touched: give up
}

// Three taps: top-left, top-right, bottom-left. Works out swapped/mirrored axes.
static void calibrateTouch() {
  long ax, ay, bx, by, cx, cy;
  if (!waitForTap(20, 20, ax, ay) || !waitForTap(300, 20, bx, by) ||
      !waitForTap(20, 220, cx, cy)) {
    Serial.println("calibration skipped (no touch) - check the touch wiring");
    return;
  }
  TouchCal c;
  c.swapXY = labs(by - ay) > labs(bx - ax);
  c.x0 = c.swapXY ? ay : ax;
  c.x1 = c.swapXY ? by : bx;
  c.y0 = c.swapXY ? ax : ay;
  c.y1 = c.swapXY ? cx : cy;
  if (abs(c.x1 - c.x0) < 500 || abs(c.y1 - c.y0) < 500) {
    Serial.println("calibration rejected - try again with /cal");
    return;
  }
  cal = c;
  prefs.putBytes("cal", &cal, sizeof(cal));
  Serial.println("calibration saved");
}

// ---------------------------------------------------------------- player
static void playText(const String& text, PlayMode mode) {
  String seq = toSequence(text);
  if (seq.length() == 0) return;
  if (playing) {
    playSeq += '/';           // queue behind current message
    playSeq += seq;
  } else {
    playSeq = seq;
    playPos = 0;
    playPhase = 0;
    playUntil = millis();
    playing = true;
    playMode = mode;
    dirtyStatus = true;
  }
  dirtyMorse = true;
}

static void playerUpdate() {
  if (!playing) return;
  uint32_t now = millis();
  if ((int32_t)(now - playUntil) < 0) return;

  if (playPhase == 1) {            // key-down finished -> 1 unit gap
    keyOff();
    playPhase = 2;
    playUntil = now + UNIT_MS;
    return;
  }
  if (playPos >= playSeq.length()) {
    playing = false;
    playMode = MODE_IDLE;
    dirtyStatus = true;
    return;
  }
  char e = playSeq[playPos++];
  playPhase = 0;
  if (e == '.')      { keyOn(); playPhase = 1; playUntil = now + UNIT_MS; }
  else if (e == '-') { keyOn(); playPhase = 1; playUntil = now + 3 * UNIT_MS; }
  else if (e == ' ') { playUntil = now + 2 * UNIT_MS; }   // 1 + 2 = letter gap (3)
  else               { playUntil = now + 4 * UNIT_MS; }   // 3 + 4 = word gap (7)

  if ((playPos - 1) % MORSE_VIEW == 0) dirtyMorse = true; // new page
  else drawMorseCell(playPos - 1);
}

// ---------------------------------------------------------------- ESP-NOW
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
#else
static void onRecv(const uint8_t* mac, const uint8_t* data, int len) {
#endif
  if (len < 2 || data[0] != PKT_MAGIC) return;
  uint8_t n = data[1];
  if (n > MAX_MSG || n > len - 2) return;
  uint8_t next = (rxHead + 1) % RX_QUEUE;
  if (next == rxTail) return;              // queue full: drop
  memcpy(rxQueue[rxHead].text, data + 2, n);
  rxQueue[rxHead].text[n] = '\0';
  rxHead = next;
}

static void radioBegin() {
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

static void radioSend(const String& text) {
  Packet p;
  p.magic = PKT_MAGIC;
  p.len = text.length();
  memcpy(p.text, text.c_str(), p.len);
  esp_now_send(BCAST, (const uint8_t*)&p, 2 + p.len);
}

// ---------------------------------------------------------------- send paths
// replay=true plays the message as sidetone (touch and serial input); button
// input was already heard live while keying, so it passes replay=false.
static void sendMessage(String msg, bool replay) {
  msg.trim();
  if (msg.length() == 0) return;
  if (msg.length() > MAX_MSG) msg = msg.substring(0, MAX_MSG);
  radioSend(msg);
  addLog('>', msg);
  if (replay) {
    playText(msg, MODE_TX);
  } else if (!playing) {              // just show the Morse
    playSeq = toSequence(msg);
    playPos = playSeq.length();
    dirtyMorse = true;
  }
  Serial.print("sent: ");
  Serial.println(msg);
}

static void handleSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      String msg;
      line.toUpperCase();
      if (line == "/CAL") {
        line = "";
        playing = false;
        playMode = MODE_IDLE;
        keyOff();
        calibrateTouch();
        redrawAll();
        continue;
      }
      for (size_t i = 0; i < line.length(); i++)
        if (line[i] == ' ' || encodeChar(line[i])) msg += line[i];
      line = "";
      if (msg.length()) { sendMessage(msg, true); Serial.println("ack"); }
    } else if (line.length() < 200) {
      line += c;
    }
  }
}

// ---------------------------------------------------------------- touch typing
static void pressKey(const Key& k) {
  // Typing takes over from the button: keep what was keyed, cancel auto-send.
  if (symBuf.length()) {
    txBuf += decodeSymbol(symBuf);
    symBuf = "";
    dirtyStatus = true;
  }
  activity = false;

  switch (k.type) {
    case K_CHAR:
    case K_SPACE:
      if (txBuf.length() < MAX_MSG) txBuf += k.ch;
      break;
    case K_DEL:
      if (txBuf.length()) txBuf.remove(txBuf.length() - 1);
      break;
    case K_SEND: {
      String msg = txBuf;
      txBuf = "";
      sendMessage(msg, true);
      break;
    }
    case K_PAGE:
      break;                           // handled when the finger lifts
  }
  dirtyCompose = true;
}

static int keyAt(int x, int y) {
  for (int i = 0; i < keyCount; i++)
    if (x >= keys[i].x && x < keys[i].x + keys[i].w &&
        y >= keys[i].y && y < keys[i].y + KEY_H) return i;
  return -1;
}

// One key per touch: the screen must be released before the next one counts.
static void handleTouch() {
  uint32_t now = millis();
  if (touch.touched()) {
    touchSeenAt = now;
    if (!touchDown) {
      touchDown = true;
      touchStartAt = now;
      heldKey = -2;                    // -2 = waiting for the contact to settle
    } else if (heldKey == -2 && now - touchStartAt >= DEBOUNCE_MS) {
      TS_Point p = touch.getPoint();
      long rx = cal.swapXY ? p.y : p.x;
      long ry = cal.swapXY ? p.x : p.y;
      int sx = map(rx, cal.x0, cal.x1, 20, 300);
      int sy = map(ry, cal.y0, cal.y1, 20, 220);
      heldKey = keyAt(constrain(sx, 0, SCR_W - 1), constrain(sy, 0, 239));
      if (heldKey >= 0) {
        drawKey(heldKey, true);
        pressKey(keys[heldKey]);
      }
    }
  } else if (touchDown && now - touchSeenAt >= 40) {
    touchDown = false;
    if (heldKey >= 0) {
      if (keys[heldKey].type == K_PAGE) {
        symbolPage = !symbolPage;
        drawKeyboard();
      } else {
        drawKey(heldKey, false);
      }
    }
    heldKey = -1;
  }
}

// ---------------------------------------------------------------- button keying
static void onPress(uint32_t now) {
  pressStart = now;
  keyOn();
}

static void onRelease(uint32_t now) {
  keyOff();
  uint32_t dur = now - pressStart;
  lastActivity = now;
  activity = true;
  if (dur >= BACKSPACE_MS) {                  // long press = backspace
    if (symBuf.length()) symBuf = "";
    else if (txBuf.length()) txBuf.remove(txBuf.length() - 1);
  } else if (symBuf.length() < 7) {
    symBuf += (dur < 2UL * UNIT_MS) ? '.' : '-';
  } else {
    symBuf = "";                              // too long: discard
  }
  dirtyStatus = dirtyCompose = true;
}

static void handleButton() {
  uint32_t now = millis();
  bool raw = (digitalRead(BTN_PIN) == LOW);
  if (raw != btnLastRaw) { btnLastRaw = raw; btnChangeAt = now; }
  if (now - btnChangeAt >= DEBOUNCE_MS && raw != btnStable) {
    btnStable = raw;
    if (playing) return;                      // ignore the button while playing
    if (btnStable) onPress(now); else onRelease(now);
  }
  if (btnStable || !activity) return;

  uint32_t gap = now - lastActivity;
  if (symBuf.length() && gap >= 3UL * UNIT_MS) {          // letter gap
    if (txBuf.length() < MAX_MSG) txBuf += decodeSymbol(symBuf);
    symBuf = "";
    dirtyStatus = dirtyCompose = true;
  }
  if (!symBuf.length() && txBuf.length() && txBuf[txBuf.length() - 1] != ' '
      && gap >= 7UL * UNIT_MS) {                           // word gap
    if (txBuf.length() < MAX_MSG) txBuf += ' ';
    dirtyCompose = true;
  }
  if (!symBuf.length() && gap >= SEND_IDLE_MS) {           // message done
    String msg = txBuf;
    txBuf = "";
    activity = false;
    sendMessage(msg, false);
    dirtyCompose = true;
  }
}

// ---------------------------------------------------------------- receive path
static void handleRx() {
  while (rxTail != rxHead) {
    String msg = String(rxQueue[rxTail].text);
    rxTail = (rxTail + 1) % RX_QUEUE;
    addLog('<', msg);
    playText(msg, MODE_RX);
    Serial.print("received: ");
    Serial.println(msg);
  }
}

// ---------------------------------------------------------------- setup / loop
void setup() {
  Serial.begin(115200);
  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUZ_PIN, OUTPUT);
  keyOff();

  // keep both chips deselected until their libraries take over
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  pinMode(TOUCH_CS, OUTPUT);
  digitalWrite(TOUCH_CS, HIGH);

  spiBegin();
  tft.begin();
  tft.setRotation(SCREEN_ROTATION);
  tft.setTextWrap(false);
  touch.begin();
  touch.setRotation(SCREEN_ROTATION);

  prefs.begin("morse", false);
  bool haveCal = prefs.getBytes("cal", &cal, sizeof(cal)) == sizeof(cal);
  if (!haveCal || digitalRead(BTN_PIN) == LOW) calibrateTouch();

  redrawAll();
  radioBegin();
  addLog('*', "Morse node ready");
  Serial.println("Type on the screen, key with the button, or send text here. /cal recalibrates.");
}

void loop() {
  handleSerial();
  handleButton();
  handleTouch();
  handleRx();
  playerUpdate();
  updateScreen();
}
