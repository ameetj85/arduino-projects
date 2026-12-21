/*
  Real-Time Air Traffic Radar - ESP32-S3 + live ADS-B data

  Board:     7.0" 800x480 CrowPanel Basic, DIS08070H (also sold as IDEAQUX)
  Libraries: LovyanGFX, ArduinoJson 7
  Settings:  ESP32S3 Dev Module, Flash 4MB, PSRAM "OPI PSRAM",
             Partition "Huge APP (3MB No OTA/1MB SPIFFS)"

  Copy secrets.example.h to secrets.h and fill in Wi-Fi, location and time zone.

  Core 0 downloads the aircraft list; core 1 (loop) animates the display, so the
  sweep keeps turning while a download is in progress.
*/

#if !__has_include("secrets.h")
#error "Copy secrets.example.h to secrets.h and fill in your details first."
#endif

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <time.h>

#include "aircraft.h"
#include "board_crowpanel7.h"
#include "radar_ui.h"
#include "secrets.h"

// ------------------------------- Settings ----------------------------------

const RadarConfig CONFIG = {
  HOME_NAME, HOME_LAT, HOME_LON,
  100,    // radar range in km (up to 460)
  6000,   // milliseconds per sweep revolution
  false,  // true also shows aircraft on the ground
};
constexpr uint8_t BRIGHTNESS = 255;            // backlight, 0-255
constexpr uint32_t FETCH_INTERVAL_MS = 10000;  // please keep at 5000 or more
constexpr uint32_t DATA_STALE_MS = 60000;      // clear the screen after this
constexpr uint32_t FRAME_MS = 40;              // 25 frames per second at best
constexpr size_t REPLY_BUFFER_BYTES = 1024 * 1024;

// Free servers that need no key. The second is used when the first fails.
// Arguments: latitude, longitude, radius in nautical miles.
const char *const SERVERS[] = {
  "https://api.adsb.lol/v2/point/%.4f/%.4f/%d",
  "https://opendata.adsb.fi/api/v3/lat/%.4f/lon/%.4f/dist/%d",
};
constexpr int SERVER_COUNT = sizeof SERVERS / sizeof SERVERS[0];

// ------------------------------ Shared state -------------------------------

SemaphoreHandle_t listLock;  // guards the three variables below
AircraftList sharedList;
uint32_t sharedVersion = 0;  // increases with every successful download
uint32_t sharedMs = 0;       // when that was

void halt(const char *message) {
  for (;;) {
    Serial.println(message);
    delay(5000);
  }
}

// -------------------------- Downloading (core 0) ---------------------------

// Keeps JSON in the 8 MB external PSRAM instead of scarce internal RAM.
struct PsramAllocator : ArduinoJson::Allocator {
  void *allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
  void deallocate(void *p) override { heap_caps_free(p); }
  void *reallocate(void *p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
} psramAllocator;

// Lets HTTPClient write a reply into memory. HTTPClient decodes chunked replies
// this way. (Asking for HTTP/1.0 to avoid chunks is refused by adsb.lol.)
class MemoryStream : public Stream {
 public:
  char *data = nullptr;
  size_t length = 0;

  size_t write(const uint8_t *src, size_t n) override {
    if (length + n > REPLY_BUFFER_BYTES) return 0;  // makes HTTPClient report an error
    memcpy(data + length, src, n);
    length += n;
    return n;
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
} reply;

bool fetchFrom(const char *server, AircraftList &out) {
  char url[128];
  snprintf(url, sizeof url, server, CONFIG.homeLat, CONFIG.homeLon,
           (int)ceilf(CONFIG.rangeKm / 1.852f));

  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  http.setReuse(false);
  http.setUserAgent("ESP32-ADSB-Radar/1.0");
  if (!http.begin(client, url)) return false;

  int code = http.GET();
  reply.length = 0;
  if (code == HTTP_CODE_OK) {
    const int written = http.writeToStream(&reply);
    if (written < 0) code = written;
  }
  http.end();
  if (code != HTTP_CODE_OK) {
    // The full URL contains your location, so only its start is printed.
    Serial.printf("%.24s... failed: %d %s\n", server, code, HTTPClient::errorToString(code).c_str());
    return false;
  }

  JsonDocument doc(&psramAllocator);
  if (const char *error = parseAircraft(reply.data, reply.length, doc, CONFIG, out)) {
    Serial.printf("Bad reply: %s\n", error);
    return false;
  }
  return true;
}

void fetchTask(void *) {
  static AircraftList fresh;
  int server = 0, failures = 0;

  for (;;) {
    for (int waited = 0; WiFi.status() != WL_CONNECTED; waited++) {
      if (waited && waited % 30 == 0) {
        Serial.println("Still no Wi-Fi, trying again");
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      }
      delay(1000);
    }

    bool ok = false;
    for (int i = 0; i < SERVER_COUNT && !ok; i++) {
      ok = fetchFrom(SERVERS[server], fresh);
      if (!ok) server = (server + 1) % SERVER_COUNT;
    }

    if (ok) {
      failures = 0;
      xSemaphoreTake(listLock, portMAX_DELAY);
      sharedList = fresh;
      sharedVersion++;
      sharedMs = millis();
      xSemaphoreGive(listLock);
      Serial.printf("%d aircraft in range\n", fresh.count);
    } else if (failures < 3) {
      failures++;
    }
    delay(FETCH_INTERVAL_MS << failures);  // back off while the servers are failing
  }
}

// --------------------------- Display (core 1) ------------------------------

CrowPanel7 lcd;
LGFX_Sprite background(&lcd);  // the fixed radar grid, in PSRAM
LGFX_Sprite band(&lcd);        // one 400x40 strip, in fast internal RAM
Contacts contacts;
AircraftList live;             // the display's own copy of the aircraft list

void drawPanel(int top, const char *clock) {
  for (int y = top / BAND_H * BAND_H; y < SCREEN_H; y += BAND_H) {
    drawPanelBand(band, y, live, CONFIG, clock);
    band.pushSprite(HALF_W, y);
  }
}

void setup() {
  Serial.begin(115200);
  if (!psramFound()) halt("No PSRAM. Select Tools > PSRAM > OPI PSRAM and upload again.");

  if (!lcd.init()) halt("Display did not start.");
  lcd.fillScreen(C_BLACK);
  pinMode(PIN_BACKLIGHT, OUTPUT);
  analogWrite(PIN_BACKLIGHT, BRIGHTNESS);

  background.setColorDepth(16);
  background.setPsram(true);
  band.setColorDepth(16);
  reply.data = (char *)ps_malloc(REPLY_BUFFER_BYTES);
  listLock = xSemaphoreCreateMutex();
  if (!background.createSprite(HALF_W, SCREEN_H) || !band.createSprite(HALF_W, BAND_H) ||
      !reply.data || !listLock)
    halt("Not enough memory.");
  drawRadarBackground(background, CONFIG.rangeKm);
  drawAirports(background, CONFIG, AIRPORTS, sizeof AIRPORTS / sizeof AIRPORTS[0]);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.nist.gov");
  if (xTaskCreatePinnedToCore(fetchTask, "fetch", 16384, nullptr, 1, nullptr, 0) != pdPASS)
    halt("Could not start the download task.");
}

void loop() {
  static uint32_t seenVersion = 0, dataMs = 0;
  static bool dataOk = false, panelDirty = true;
  static float lastSweep = 0;
  static char lastClock[9] = "";

  const uint32_t now = millis();

  // Pick up a new aircraft list, if the download task has one.
  xSemaphoreTake(listLock, portMAX_DELAY);
  if (sharedVersion != seenVersion) {
    seenVersion = sharedVersion;
    dataMs = sharedMs;
    live = sharedList;
    dataOk = panelDirty = true;
  }
  xSemaphoreGive(listLock);
  // Signed, because the download task may have stamped it just after `now`.
  if (dataOk && (int32_t)(now - dataMs) > (int32_t)DATA_STALE_MS) {
    live.count = 0;
    dataOk = false;
    panelDirty = true;
  }

  // Radar half: redrawn every frame.
  const float sweep = (now % CONFIG.sweepMs) * 360.0f / CONFIG.sweepMs;
  contacts.sweep(live, lastSweep, sweep, now, CONFIG.sweepMs);
  lastSweep = sweep;
  const char *status = dataOk ? "REAL ADS-B" : WiFi.status() == WL_CONNECTED ? "NO DATA" : "NO WI-FI";
  const uint16_t *grid = (const uint16_t *)background.getBuffer();
  for (int y = 0; y < SCREEN_H; y += BAND_H) {
    drawRadarBand(band, y, grid, contacts, live, CONFIG, sweep, now, status, dataOk);
    band.pushSprite(0, y);
  }

  // Information half: only when something on it changed.
  char clock[9] = "--:--:--";
  const time_t t = time(nullptr);
  if (t > 1700000000) {  // the clock has been set from the Internet
    struct tm local;
    localtime_r(&t, &local);
    strftime(clock, sizeof clock, "%H:%M:%S", &local);
  }
  if (panelDirty || strcmp(clock, lastClock) != 0) {
    drawPanel(panelDirty ? 0 : CLOCK_TOP, clock);
    strcpy(lastClock, clock);
    panelDirty = false;
  }

  const uint32_t used = millis() - now;
  delay(used < FRAME_MS ? FRAME_MS - used : 1);
}
