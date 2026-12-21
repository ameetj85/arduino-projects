// Everything drawn on the screen. This file knows nothing about Wi-Fi or the
// board, so it can also be compiled on a PC to check the layout.
//
// The screen is two 400x480 halves. Each half is drawn in horizontal bands into
// one small, fast canvas; `oy` is the screen row at the top of the band, so
// every y coordinate below is written as `y - oy`.
#pragma once

#include <LovyanGFX.hpp>

#include "aircraft.h"

constexpr int HALF_W = 400, SCREEN_H = 480, BAND_H = 40;

constexpr uint16_t rgb(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t C_BLACK = 0;
constexpr uint16_t C_GRID = rgb(0, 28, 8);
constexpr uint16_t C_RING = rgb(30, 130, 50);
constexpr uint16_t C_GREEN = rgb(110, 240, 120);
constexpr uint16_t C_YELLOW = rgb(240, 230, 90);
constexpr uint16_t C_WHITE = rgb(225, 235, 225);
constexpr uint16_t C_RED = rgb(255, 80, 60);

constexpr int DIAL_X = 200, DIAL_Y = 242, DIAL_R = 184;
constexpr int TRAIL_DEG = 54;   // length of the glowing wedge behind the sweep
constexpr int TABLE_ROWS = 12;

inline int polarX(int cx, float r, float deg) { return cx + lroundf(r * sinf(deg * (float)M_PI / 180)); }
inline int polarY(int cy, float r, float deg) { return cy - lroundf(r * cosf(deg * (float)M_PI / 180)); }

// Aircraft colour by altitude, scaled by brightness 0..1.
inline uint16_t altitudeColor(int32_t ft, float k = 1) {
  int r = 60, g = 150, b = 255;                         // 30,000 ft and up: blue
  if (ft == ALT_UNKNOWN) r = 190, g = 190, b = 190;     // not reported: grey
  else if (ft < 10000) r = 255, g = 170, b = 40;        // below 10,000 ft: orange
  else if (ft < 30000) r = 70, g = 255, b = 130;        // in between: green
  return rgb(r * k, g * k, b * k);
}

inline void text(LGFX_Sprite &g, const char *s, int x, int y, uint16_t color,
                 int size = 1, textdatum_t datum = textdatum_t::top_left,
                 const lgfx::IFont *font = &fonts::Font0) {
  g.setFont(font);
  g.setTextSize(size);
  g.setTextDatum(datum);
  g.setTextColor(color);
  g.drawString(s, x, y);
}

// ---------------------------------------------------------------------------
// Radar contacts: what the sweep has "painted" so far
// ---------------------------------------------------------------------------

struct Blip {
  Aircraft ac;         // snapshot from the moment the sweep crossed it
  uint32_t paintedMs;
};

class Contacts {
 public:
  Blip blips[MAX_AIRCRAFT];
  int count = 0;

  // Moves the sweep from one angle to another: every aircraft it crosses is
  // painted at its latest position, and blips it does not renew disappear.
  void sweep(const AircraftList &live, float from, float to, uint32_t now, uint32_t sweepMs) {
    for (int i = 0; i < count;) {
      const bool expired = now - blips[i].paintedMs > sweepMs + sweepMs / 4;
      const bool gone = crossed(blips[i].ac.bearing, from, to) && !contains(live, blips[i].ac.id);
      if (expired || gone) blips[i] = blips[--count];
      else i++;
    }
    for (int i = 0; i < live.count; i++)
      if (crossed(live.items[i].bearing, from, to)) paint(live.items[i], now);
  }

 private:
  static bool crossed(float bearing, float from, float to) {
    return fmodf(bearing - from + 360, 360) < fmodf(to - from + 360, 360);
  }
  static bool contains(const AircraftList &live, uint32_t id) {
    for (int i = 0; i < live.count; i++)
      if (live.items[i].id == id) return true;
    return false;
  }
  void paint(const Aircraft &ac, uint32_t now) {
    int i = 0;
    while (i < count && blips[i].ac.id != ac.id) i++;
    if (i == count) {
      if (count == MAX_AIRCRAFT) return;
      count++;
    }
    blips[i] = {ac, now};
  }
};

// ---------------------------------------------------------------------------
// Left half: the radar
// ---------------------------------------------------------------------------

// The parts that never change. Drawn once into a full-size sprite; pure black
// is treated as transparent so the sweep can glow from behind the grid.
inline void drawRadarBackground(LGFX_Sprite &g, float rangeKm) {
  char s[16];
  g.fillScreen(C_BLACK);
  for (int x = 20; x < HALF_W; x += 20) g.drawFastVLine(x, 0, SCREEN_H, C_GRID);
  for (int y = 20; y < SCREEN_H; y += 20) g.drawFastHLine(0, y, HALF_W, C_GRID);
  g.drawRect(0, 0, HALF_W - 2, SCREEN_H, C_RING);

  // Range rings, spokes and degree ticks.
  for (int i = 1; i < 5; i++) g.drawCircle(DIAL_X, DIAL_Y, DIAL_R * i / 5, C_RING);
  for (int d = 0; d < 360; d += 30)
    g.drawLine(DIAL_X, DIAL_Y, polarX(DIAL_X, DIAL_R, d), polarY(DIAL_Y, DIAL_R, d), C_RING);
  for (int d = 0; d < 360; d += 5) {
    const int len = d % 30 == 0 ? 10 : 5;
    g.drawLine(polarX(DIAL_X, DIAL_R, d), polarY(DIAL_Y, DIAL_R, d),
               polarX(DIAL_X, DIAL_R - len, d), polarY(DIAL_Y, DIAL_R - len, d), C_GREEN);
  }
  for (int i = 0; i < 3; i++) g.drawCircle(DIAL_X, DIAL_Y, DIAL_R + i, C_GREEN);

  for (int d = 0; d < 360; d += 30) {
    snprintf(s, sizeof s, "%d", d);
    text(g, s, polarX(DIAL_X, DIAL_R - 25, d), polarY(DIAL_Y, DIAL_R - 25, d), C_GREEN, 2,
         textdatum_t::middle_center);
  }
  for (int i = 1; i <= 5; i++) {
    snprintf(s, sizeof s, "%.0fkm", rangeKm * i / 5);
    text(g, s, DIAL_X + (i == 5 ? 12 : 4), DIAL_Y - DIAL_R * i / 5 + 4, C_YELLOW);
  }

  // Compass rose.
  const int cx = 38, cy = 438;
  for (int d = 0; d < 360; d += 90) {
    g.fillTriangle(polarX(cx, 18, d), polarY(cy, 18, d), polarX(cx, 5, d + 90),
                   polarY(cy, 5, d + 90), polarX(cx, 5, d - 90), polarY(cy, 5, d - 90),
                   d == 0 ? C_GREEN : C_RING);
  }
  g.drawCircle(cx, cy, 12, C_RING);
  text(g, "N", cx, cy - 25, C_GREEN, 1, textdatum_t::middle_center);
  text(g, "S", cx + 1, cy + 25, C_GREEN, 1, textdatum_t::middle_center);
  text(g, "E", cx + 25, cy, C_GREEN, 1, textdatum_t::middle_center);
  text(g, "W", cx - 24, cy, C_GREEN, 1, textdatum_t::middle_center);

  // Captions and frame of the two small gauges on the right.
  text(g, "RANGE/AC", 358, 8, C_GREEN, 1, textdatum_t::top_center);
  for (int i = 0; i < 3; i++) {
    snprintf(s, sizeof s, "%.0f", rangeKm * (i + 1) / 3);
    text(g, s, 334 + i * 24, 62, C_GREEN, 1, textdatum_t::top_center);
  }
  text(g, "SWEEP", 364, 404, C_GREEN, 1, textdatum_t::top_center);
  g.drawCircle(364, 436, 20, C_GREEN);
}

// Airports as small hollow squares with their codes, added to the background.
// Red, unlike any altitude colour, so they are easy to tell from aircraft.
inline void drawAirports(LGFX_Sprite &g, const RadarConfig &cfg, const Airport *airports,
                         size_t n) {
  constexpr uint16_t C_AIRPORT = C_RED;
  for (size_t i = 0; i < n; i++) {
    float km, deg;
    locate(cfg.homeLat, cfg.homeLon, airports[i].lat, airports[i].lon, km, deg);
    const float r = DIAL_R * km / cfg.rangeKm;
    if (r > DIAL_R - 6) continue;  // beyond the range, or on the rim
    const int x = polarX(DIAL_X, r, deg), y = polarY(DIAL_Y, r, deg);
    g.drawRect(x - 3, y - 3, 7, 7, C_AIRPORT);
    const int w = 6 * strlen(airports[i].code);
    const bool left = x + 7 + w > DIAL_X + sqrtf(DIAL_R * DIAL_R - (y - DIAL_Y) * (y - DIAL_Y)) - 4;
    text(g, airports[i].code, left ? x - 6 - w : x + 7, y - 3, C_AIRPORT);
  }
}

inline void drawRadarBand(LGFX_Sprite &g, int oy, const uint16_t *background,
                          const Contacts &contacts, const AircraftList &live,
                          const RadarConfig &cfg, float sweepDeg, uint32_t now,
                          const char *status, bool statusOk) {
  char s[16];
  g.fillScreen(C_BLACK);

  // 1. The fading wedge behind the sweep line.
  if (oy <= DIAL_Y + DIAL_R && oy + BAND_H > DIAL_Y - DIAL_R) {
    for (int d = TRAIL_DEG; d > 0; d -= 2) {
      const float k = 1.0f - (float)d / (TRAIL_DEG + 2);
      const float a = sweepDeg - d, b = std::min(a + 2.5f, sweepDeg);
      g.fillTriangle(DIAL_X, DIAL_Y - oy,
                     polarX(DIAL_X, DIAL_R - 1, a), polarY(DIAL_Y, DIAL_R - 1, a) - oy,
                     polarX(DIAL_X, DIAL_R - 1, b), polarY(DIAL_Y, DIAL_R - 1, b) - oy,
                     rgb(10 * k, 190 * k, 50 * k));
    }
  }

  // 2. The dial on top of it, except that the faint square grid stays behind the
  // glow. Both buffers hold RGB565 with its two bytes swapped.
  const uint16_t faint = __builtin_bswap16(C_GRID);
  uint16_t *dst = (uint16_t *)g.getBuffer();
  const uint16_t *src = background + oy * HALF_W;
  for (int i = 0; i < HALF_W * BAND_H; i++)
    if (src[i] && (src[i] != faint || !dst[i])) dst[i] = src[i];

  // 3. The sweep line itself.
  g.drawLine(DIAL_X, DIAL_Y - oy, polarX(DIAL_X, DIAL_R, sweepDeg),
             polarY(DIAL_Y, DIAL_R, sweepDeg) - oy, rgb(170, 255, 170));
  g.fillCircle(DIAL_X, DIAL_Y - oy, 3, C_GREEN);

  // 4. Painted aircraft: bright when the sweep crosses them, then fading.
  for (int i = 0; i < contacts.count; i++) {
    const Blip &b = contacts.blips[i];
    const float r = DIAL_R * b.ac.distanceKm / cfg.rangeKm;
    const int x = polarX(DIAL_X, r, b.ac.bearing), y = polarY(DIAL_Y, r, b.ac.bearing) - oy;
    if (y < -12 || y > BAND_H + 12) continue;
    const float age = (float)(now - b.paintedMs) / cfg.sweepMs;  // in revolutions
    const float k = std::max(0.2f, 1 - 0.8f * age);
    if (age < 0.08f) g.drawCircle(x, y, 7, altitudeColor(b.ac.altitudeFt, 0.7f));
    g.fillCircle(x, y, 4, altitudeColor(b.ac.altitudeFt, k));
    if (age < 0.35f) {
      const int w = 6 * strlen(b.ac.callsign);
      text(g, b.ac.callsign, x + 8 + w > HALF_W - 4 ? x - 8 - w : x + 8, y - 4, C_WHITE);
    }
  }

  // 5. Corner read-outs.
  if (oy < 80) {
    text(g, status, 8, 8 - oy, statusOk ? C_GREEN : C_RED, 2);
    snprintf(s, sizeof s, "AC: %d", live.count);
    text(g, s, 8, 28 - oy, C_GREEN, 2);

    // Aircraft count in each third of the range, as stacked segments.
    int bins[3] = {}, most = 0;
    for (int i = 0; i < live.count; i++)
      bins[std::min(2, (int)(live.items[i].distanceKm * 3 / cfg.rangeKm))]++;
    for (int n : bins) most = std::max(most, n);
    const int perSegment = std::max(1, (most + 7) / 8);
    for (int i = 0; i < 3; i++)
      for (int k = 0; k * perSegment < bins[i]; k++)
        g.fillRect(325 + i * 24, 54 - k * 5 - oy, 18, 4, C_GREEN);
  }
  if (oy + BAND_H > 400) {
    g.fillTriangle(polarX(364, 17, sweepDeg), polarY(436, 17, sweepDeg) - oy,
                   polarX(364, 10, sweepDeg + 150), polarY(436, 10, sweepDeg + 150) - oy,
                   polarX(364, 10, sweepDeg - 150), polarY(436, 10, sweepDeg - 150) - oy, C_GREEN);
    snprintf(s, sizeof s, "%03d", (int)sweepDeg % 360);
    text(g, s, 365, 460 - oy, C_YELLOW, 2, textdatum_t::top_center);
  }
}

// ---------------------------------------------------------------------------
// Right half: aircraft table, home position and clock
// ---------------------------------------------------------------------------

constexpr int CLOCK_TOP = 392;  // only rows from here down change every second

inline void drawPanelBand(LGFX_Sprite &g, int oy, const AircraftList &live,
                          const RadarConfig &cfg, const char *clock) {
  constexpr auto L = textdatum_t::top_left, R = textdatum_t::top_right, C = textdatum_t::top_center;
  const auto *mono = &fonts::AsciiFont8x16;
  char s[40];
  g.fillScreen(C_BLACK);
  g.drawRect(2, -oy, HALF_W - 2, 320, C_RING);
  g.drawRect(2, 324 - oy, HALF_W - 2, 62, C_RING);
  g.drawRect(2, CLOCK_TOP - oy, HALF_W - 2, SCREEN_H - CLOCK_TOP, C_RING);

  text(g, "DETECTED AIRCRAFT", HALF_W / 2, 9 - oy, C_GREEN, 2, C);
  text(g, "CALLSIGN", 22, 35 - oy, C_GREEN, 1, L);
  text(g, "KM", 120, 35 - oy, C_GREEN, 1, R);
  text(g, "ALT FT", 168, 35 - oy, C_GREEN, 1, R);
  text(g, "KT", 202, 35 - oy, C_GREEN, 1, R);
  text(g, "TYPE", 212, 35 - oy, C_GREEN, 1, L);
  text(g, "LAT", 314, 35 - oy, C_GREEN, 1, R);
  text(g, "LON", 390, 35 - oy, C_GREEN, 1, R);
  g.drawFastHLine(8, 46 - oy, HALF_W - 16, C_RING);

  const int shown = std::min(live.count, TABLE_ROWS);
  for (int i = 0; i < shown; i++) {
    const Aircraft &a = live.items[i];
    const int y = 51 + i * 21 - oy;
    if (y <= -17 || y >= BAND_H) continue;
    g.fillCircle(13, y + 8, 4, altitudeColor(a.altitudeFt));
    text(g, a.callsign, 22, y, C_YELLOW, 1, L, mono);
    snprintf(s, sizeof s, "%.0f", a.distanceKm);
    text(g, s, 120, y, C_WHITE, 1, R, mono);
    if (a.altitudeFt == ALT_UNKNOWN) strcpy(s, "--");
    else snprintf(s, sizeof s, "%ld", (long)a.altitudeFt);
    text(g, s, 168, y, C_WHITE, 1, R, mono);
    if (a.speedKt < 0) strcpy(s, "--");
    else snprintf(s, sizeof s, "%d", a.speedKt);
    text(g, s, 202, y, C_WHITE, 1, R, mono);
    text(g, a.type[0] ? a.type : "--", 212, y, C_GREEN, 1, L, mono);
    snprintf(s, sizeof s, "%.3f", a.lat);
    text(g, s, 314, y, C_WHITE, 1, R, mono);
    snprintf(s, sizeof s, "%.3f", a.lon);
    text(g, s, 390, y, C_WHITE, 1, R, mono);
  }
  if (live.count == 0) {
    text(g, "NO AIRCRAFT IN RANGE", HALF_W / 2, 160 - oy, C_RING, 2, C);
  } else if (live.count > shown) {
    snprintf(s, sizeof s, "NEAREST %d OF %d", shown, live.count);
    text(g, s, HALF_W / 2, 307 - oy, C_GREEN, 1, C);
  }

  text(g, cfg.homeName, HALF_W / 2, 333 - oy, C_GREEN, 2, C);
  snprintf(s, sizeof s, "%.4f / %.4f", cfg.homeLat, cfg.homeLon);
  text(g, s, HALF_W / 2, 360 - oy, C_YELLOW, 2, C);

  text(g, "TIME:", HALF_W / 2, 400 - oy, C_GREEN, 2, C);
  text(g, clock, HALF_W / 2 + 2, 427 - oy, C_YELLOW, 5, C);
}
