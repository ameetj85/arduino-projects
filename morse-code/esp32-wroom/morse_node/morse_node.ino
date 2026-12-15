/*
 * Morse node - ESP-WROOM-32 (30-pin DevKit) + 128x64 SSD1306 I2C OLED (GME12864-13)
 *
 * Flash the SAME sketch to both boards. Each node can:
 *   - key Morse with a push button      (decoded, shown, sent over ESP-NOW)
 *   - accept text on the serial port    (shown, sent over ESP-NOW)
 *   - receive messages over ESP-NOW     (shown, played on LED + buzzer)
 *
 * Wiring (see schematic.svg / wiring-breadboard.svg):
 *   OLED SDA -> GPIO21   OLED SCL -> GPIO22   OLED VCC -> 3V3   OLED GND -> GND
 *   Button   -> GPIO25 (other leg to GND, internal pull-up)
 *   LED      -> GPIO26 via 330 ohm to GND
 *   Buzzer   -> GPIO27 via 1k to base of 2N3904 (buzzer on collector)
 *
 * Libraries: Adafruit SSD1306, Adafruit GFX.
 * Board:     "ESP32 Dev Module" or "DOIT ESP32 DEVKIT V1" (Espressif esp32 package).
 */

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Declared before everything else so Arduino's auto-generated prototypes see it.
enum PlayMode { MODE_IDLE, MODE_TX, MODE_RX };

// ---------------------------------------------------------------- config
#define BTN_PIN        25        // GPIO numbers (not D-labels): see the pin map in README
#define LED_PIN        26
#define BUZ_PIN        27
#define I2C_SDA        21
#define I2C_SCL        22

#define OLED_W         128
#define OLED_H         64
#define OLED_ADDR      0x3C      // try 0x3D if the display stays blank

#define UNIT_MS        120       // one Morse "dit" (~10 WPM)
#define DEBOUNCE_MS    20
#define BACKSPACE_MS   1000      // press this long = delete last char
#define SEND_IDLE_MS   3000      // idle after keying -> send message
#define TONE_HZ        700

#define MAX_MSG        100
#define LOG_ROWS       6         // text rows 1..6, row 0 = status, row 7 = compose
#define COLS           21
#define RX_QUEUE       4
#define PKT_MAGIC      0xA7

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

// ---------------------------------------------------------------- globals
Adafruit_SSD1306 display(OLED_W, OLED_H, &Wire, -1);
bool displayOk = false;
bool dirty = true;
uint32_t lastDraw = 0;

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

// keying state
String   symBuf;          // current dits/dahs, e.g. ".-"
String   txBuf;           // decoded characters waiting to be sent
bool     btnStable = false, btnLastRaw = false;
uint32_t btnChangeAt = 0, pressStart = 0, lastActivity = 0;
bool     activity = false;   // true after a release until message is sent

// Morse player (non-blocking)
PlayMode playMode = MODE_IDLE;
String   playSeq;            // '.', '-', ' ' (letter gap), '/' (word gap)
size_t   playPos = 0;
uint8_t  playPhase = 0;      // 0 = next element, 1 = key down, 2 = after key up
uint32_t playUntil = 0;
bool     playing = false;

// ---------------------------------------------------------------- output helpers
static void keyOn()  { digitalWrite(LED_PIN, HIGH); tone(BUZ_PIN, TONE_HZ); }
static void keyOff() { digitalWrite(LED_PIN, LOW);  noTone(BUZ_PIN); }

// ---------------------------------------------------------------- display
static void addLog(char prefix, const String& text) {
  const size_t w = COLS - 2;
  for (size_t i = 0; i < text.length() || i == 0; i += w) {
    String row = String(i == 0 ? prefix : ' ') + " " + text.substring(i, i + w);
    for (int r = 0; r < LOG_ROWS - 1; r++) logRows[r] = logRows[r + 1];
    logRows[LOG_ROWS - 1] = row;
    if (text.length() == 0) break;
  }
  dirty = true;
}

static void drawScreen() {
  if (!displayOk) return;
  display.clearDisplay();
  display.setTextSize(1);

  // status bar (inverted)
  display.fillRect(0, 0, OLED_W, 8, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setCursor(2, 0);
  display.print(playMode == MODE_TX ? "TX" : playMode == MODE_RX ? "RX" : "IDLE");
  String sym = symBuf;
  display.setCursor(OLED_W - 6 * sym.length() - 2, 0);
  display.print(sym);

  // log
  display.setTextColor(SSD1306_WHITE);
  for (int r = 0; r < LOG_ROWS; r++) {
    display.setCursor(0, 8 * (r + 1));
    display.print(logRows[r]);
  }

  // compose line (what is being keyed)
  String c = "> " + txBuf + "_";
  if (c.length() > COLS) c = "> ..." + c.substring(c.length() - (COLS - 5));
  display.setCursor(0, 56);
  display.print(c);

  display.display();
}

// ---------------------------------------------------------------- player
static void playText(const String& text, PlayMode mode) {
  String seq;
  for (size_t i = 0; i < text.length(); i++) {
    char c = text[i];
    if (c == ' ') { seq += '/'; continue; }
    const char* code = encodeChar(c);
    if (!code) continue;
    seq += code;
    seq += ' ';
  }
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
  }
  dirty = true;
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
    playSeq = "";
    dirty = true;
    return;
  }
  char e = playSeq[playPos++];
  playPhase = 0;
  if (e == '.')      { keyOn(); playPhase = 1; playUntil = now + UNIT_MS; }
  else if (e == '-') { keyOn(); playPhase = 1; playUntil = now + 3 * UNIT_MS; }
  else if (e == ' ') { playUntil = now + 2 * UNIT_MS; }   // 1 + 2 = letter gap (3)
  else               { playUntil = now + 4 * UNIT_MS; }   // 3 + 4 = word gap (7)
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
// replay=true plays the message as sidetone (serial input); button input was
// already heard live while keying, so it passes replay=false.
static void sendMessage(String msg, bool replay) {
  msg.trim();
  if (msg.length() == 0) return;
  if (msg.length() > MAX_MSG) msg = msg.substring(0, MAX_MSG);
  radioSend(msg);
  addLog('>', msg);
  if (replay) playText(msg, MODE_TX);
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
      for (size_t i = 0; i < line.length(); i++)
        if (line[i] == ' ' || encodeChar(line[i])) msg += line[i];
      line = "";
      if (msg.length()) { sendMessage(msg, true); Serial.println("ack"); }
    } else if (line.length() < 200) {
      line += c;
    }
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
  dirty = true;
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
    txBuf += decodeSymbol(symBuf);
    symBuf = "";
    dirty = true;
  }
  if (!symBuf.length() && txBuf.length() && txBuf[txBuf.length() - 1] != ' '
      && gap >= 7UL * UNIT_MS) {                           // word gap
    txBuf += ' ';
    dirty = true;
  }
  if (!symBuf.length() && gap >= SEND_IDLE_MS) {           // message done
    String msg = txBuf;
    txBuf = "";
    activity = false;
    sendMessage(msg, false);
    dirty = true;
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

  Wire.begin(I2C_SDA, I2C_SCL);   // ESP32 default I2C: SDA = GPIO21, SCL = GPIO22
  displayOk = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (!displayOk) Serial.println("OLED not found - check wiring/address");

  radioBegin();
  addLog('*', "Morse node ready");
  Serial.println("Type a message + Enter to send. Key with the button.");
}

void loop() {
  handleSerial();
  handleButton();
  handleRx();
  playerUpdate();

  if (dirty && millis() - lastDraw >= 50) {
    lastDraw = millis();
    dirty = false;
    drawScreen();
  }
}
