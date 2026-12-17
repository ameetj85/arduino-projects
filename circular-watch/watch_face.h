// Draws the analog watch face into a horizontal strip ("band") of RGB565 pixels.
//
// A full 240 x 240 frame needs one 115 KB block, which an ESP32 without PSRAM
// often cannot allocate. The sketch therefore draws the face in four strips,
// reusing one small buffer. Everything is anti-aliased, and only finished
// strips go to the screen, so the hands move without flicker.
#pragma once

#include <Adafruit_GFX.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSerifBold24pt7b.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

constexpr int SCREEN_SIZE = 240;
constexpr int BAND_HEIGHT = 60;   // must divide SCREEN_SIZE exactly

struct Band {
  uint16_t *pixels;               // SCREEN_SIZE * BAND_HEIGHT values
  int top;                        // screen row of the first buffer row
};

struct WatchTime {
  bool valid;                     // false: draw "NO RTC" instead of hands
  int hour, minute, second, day;
  int weekday;                    // 0 = Sunday
};

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// ---- Appearance: change these to restyle the watch ------------------------
constexpr uint16_t DIAL_COLOR   = rgb(250, 250, 246);
constexpr uint16_t INK_COLOR    = rgb(12, 12, 14);
constexpr uint16_t RED_COLOR    = rgb(214, 36, 36);
constexpr uint16_t SECOND_COLOR = rgb(120, 126, 134);
constexpr uint16_t BEZEL_COLOR  = rgb(160, 166, 172);
constexpr uint16_t WINDOW_COLOR = rgb(255, 255, 255);

constexpr char DIAL_NAME[]     = "Veritas";       // above the center, serif
constexpr char DIAL_SUBTITLE[] = "CHRONOMÈTRE";   // under the name, tracked-out sans
constexpr char DIAL_LINE1[] = "QUARTZ";   // below the center
constexpr char DIAL_LINE2[] = "DS3231";

constexpr const char *WEEKDAYS[] = {"Sun", "Mon", "Tue", "Wed",
                                    "Thu", "Fri", "Sat"};

constexpr float CENTER = (SCREEN_SIZE - 1) / 2.0f;
constexpr float DIAL_RADIUS = 117.5f;
// ---------------------------------------------------------------------------

// Mix a color over an existing pixel. coverage: 0 = none, 1 = opaque.
inline void blendPixel(Band &band, int x, int y, uint16_t color, float coverage) {
  if (coverage <= 0) return;
  uint16_t &p = band.pixels[(y - band.top) * SCREEN_SIZE + x];
  if (coverage >= 1) { p = color; return; }
  const int a = (int)(coverage * 256);
  const int r = ((p >> 11) * (256 - a) + (color >> 11) * a) >> 8;
  const int g = (((p >> 5) & 63) * (256 - a) + ((color >> 5) & 63) * a) >> 8;
  const int b = ((p & 31) * (256 - a) + (color & 31) * a) >> 8;
  p = (r << 11) | (g << 5) | b;
}

// Pixel range of a shape, clipped to the screen and the current band.
struct Box { int x0, y0, x1, y1; };

inline Box clipBox(const Band &band, float x0, float y0, float x1, float y1) {
  Box b = {(int)floorf(x0), (int)floorf(y0), (int)ceilf(x1), (int)ceilf(y1)};
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < band.top) b.y0 = band.top;
  if (b.x1 > SCREEN_SIZE - 1) b.x1 = SCREEN_SIZE - 1;
  if (b.y1 > band.top + BAND_HEIGHT - 1) b.y1 = band.top + BAND_HEIGHT - 1;
  return b;
}

// Round-ended line whose half-width changes evenly from w0 to w1.
inline void drawLine(Band &band, float x0, float y0, float x1, float y1,
                     float w0, float w1, uint16_t color) {
  const float reach = fmaxf(w0, w1) + 1;
  const Box box = clipBox(band, fminf(x0, x1) - reach, fminf(y0, y1) - reach,
                          fmaxf(x0, x1) + reach, fmaxf(y0, y1) + reach);
  const float dx = x1 - x0, dy = y1 - y0;
  const float invLen2 = 1.0f / fmaxf(dx * dx + dy * dy, 0.0001f);
  for (int y = box.y0; y <= box.y1; y++) {
    for (int x = box.x0; x <= box.x1; x++) {
      float t = ((x - x0) * dx + (y - y0) * dy) * invLen2;
      t = t < 0 ? 0 : (t > 1 ? 1 : t);
      const float ex = x - (x0 + t * dx), ey = y - (y0 + t * dy);
      const float d2 = ex * ex + ey * ey;
      if (d2 >= reach * reach) continue;
      blendPixel(band, x, y, color, w0 + (w1 - w0) * t + 0.5f - sqrtf(d2));
    }
  }
}

inline void drawDisc(Band &band, float cx, float cy, float radius, uint16_t color) {
  drawLine(band, cx, cy, cx, cy, radius, radius, color);
}

// Line along a clock direction, from radius r0 to r1 (negative r0 = tail).
inline void drawRadial(Band &band, float turn, float r0, float r1,
                       float w0, float w1, uint16_t color) {
  const float a = turn * 2 * (float)M_PI;
  const float s = sinf(a), c = cosf(a);
  drawLine(band, CENTER + s * r0, CENTER - c * r0,
           CENTER + s * r1, CENTER - c * r1, w0, w1, color);
}

inline void fillBox(Band &band, int x0, int y0, int x1, int y1, uint16_t color) {
  const Box b = clipBox(band, x0, y0, x1, y1);
  for (int y = b.y0; y <= b.y1; y++)
    for (int x = b.x0; x <= b.x1; x++) blendPixel(band, x, y, color, 1);
}

// Reads one character of UTF-8 text. The fonts hold only ASCII, so È and É
// come back as E with an accent, which drawText draws as a separate stroke.
enum Accent { NO_ACCENT, GRAVE, ACUTE };

inline const char *nextChar(const char *s, char &base, Accent &accent) {
  accent = NO_ACCENT;
  if ((uint8_t)s[0] == 0xC3 && s[1]) {
    const uint8_t c = s[1];
    base = (c == 0x88 || c == 0x89) ? 'E' : '?';
    accent = c == 0x88 ? GRAVE : (c == 0x89 ? ACUTE : NO_ACCENT);
    return s + 2;
  }
  base = *s;
  return s + 1;
}

// Text centered on (cx, cy). The 24 pt bitmap font is scaled down to the given
// capital height, sampling each pixel 4 x 4 times to give smooth edges.
// stretch below 1 makes the letters narrower; tracking adds that many screen
// pixels between letters.
inline void drawText(Band &band, const char *text, float cx, float cy,
                     float capHeight, float stretch, uint16_t color,
                     const GFXfont &font = FreeSansBold24pt7b,
                     float tracking = 0) {
  constexpr int SAMPLES = 4;
  const float fontCapHeight = font.glyph['H' - font.first].height;
  const float sy = capHeight / fontCapHeight, sx = sy * stretch;
  const float track = tracking / sx;           // in font units
  char base;
  Accent accent;

  // Horizontal extent of the visible ink, in font units.
  float left = 1e6f, right = -1e6f, pen = 0;
  for (const char *c = text; *c;) {
    c = nextChar(c, base, accent);
    const GFXglyph &g = font.glyph[(uint8_t)base - font.first];
    if (g.width) {
      left = fminf(left, pen + g.xOffset);
      right = fmaxf(right, pen + g.xOffset + g.width);
    }
    pen += g.xAdvance + track;
  }

  const float originX = cx - (left + right) / 2 * sx;
  const float baseline = cy + capHeight / 2;
  pen = 0;
  for (const char *c = text; *c;) {
    c = nextChar(c, base, accent);
    const GFXglyph &g = font.glyph[(uint8_t)base - font.first];
    const uint8_t *bits = font.bitmap + g.bitmapOffset;
    const float gx = originX + (pen + g.xOffset) * sx;
    const float gy = baseline + g.yOffset * sy;
    const Box box = clipBox(band, gx - 1, gy - 1,
                            gx + g.width * sx + 1, gy + g.height * sy + 1);
    for (int y = box.y0; y <= box.y1; y++) {
      for (int x = box.x0; x <= box.x1; x++) {
        int hits = 0;
        for (int j = 0; j < SAMPLES; j++) {
          const int v = (int)floorf((y - 0.5f + (j + 0.5f) / SAMPLES - gy) / sy);
          if (v < 0 || v >= g.height) continue;
          for (int i = 0; i < SAMPLES; i++) {
            const int u = (int)floorf((x - 0.5f + (i + 0.5f) / SAMPLES - gx) / sx);
            if (u < 0 || u >= g.width) continue;
            const int bit = v * g.width + u;
            hits += (bits[bit >> 3] >> (7 - (bit & 7))) & 1;
          }
        }
        blendPixel(band, x, y, color, hits / (float)(SAMPLES * SAMPLES));
      }
    }
    if (accent != NO_ACCENT) {
      const float mid = gx + g.width * sx / 2, dir = accent == GRAVE ? 1 : -1;
      const float w = fmaxf(capHeight * 0.06f, 0.45f);
      drawLine(band, mid - dir * capHeight * 0.14f, gy - capHeight * 0.48f,
               mid + dir * capHeight * 0.08f, gy - capHeight * 0.16f,
               w, w, color);
    }
    pen += g.xAdvance + track;
  }
}

inline void drawDial(Band &band, const WatchTime &t) {
  for (int y = band.top; y < band.top + BAND_HEIGHT; y++)
    for (int x = 0; x < SCREEN_SIZE; x++) blendPixel(band, x, y, BEZEL_COLOR, 1);
  drawDisc(band, CENTER, CENTER, DIAL_RADIUS, DIAL_COLOR);

  for (int i = 0; i < 60; i++) {
    const bool hourMark = i % 5 == 0;
    const float w = hourMark ? 1.3f : 0.5f;
    drawRadial(band, i / 60.0f, hourMark ? 107 : 110, 114, w, w, INK_COLOR);
  }

  char label[12];
  for (int h = 1; h <= 12; h++) {
    if (h == 3) continue;                       // the date window is here
    const float a = h / 12.0f * 2 * (float)M_PI;
    const float s = sinf(a), c = cosf(a);
    snprintf(label, sizeof(label), "%d", h);
    drawText(band, label, CENTER + s * 90, CENTER - c * 90, 23, 0.82f, INK_COLOR);
    snprintf(label, sizeof(label), "%d", h + 12);
    drawText(band, label, CENTER + s * 64, CENTER - c * 64, 8, 0.95f, RED_COLOR);
  }

  drawText(band, DIAL_NAME, CENTER, 79, 13, 1.0f, INK_COLOR,
           FreeSerifBold24pt7b, 0.8f);
  drawText(band, DIAL_SUBTITLE, CENTER, 95, 5.5f, 1.0f, INK_COLOR,
           FreeSansBold24pt7b, 1.6f);
  drawText(band, DIAL_LINE1, CENTER, 150, 7, 1.1f, INK_COLOR);
  drawText(band, DIAL_LINE2, CENTER, 161, 6, 1.0f, INK_COLOR);

  // Weekday and date windows at 3 o'clock, separated by a thin divider.
  fillBox(band, 156, 107, 217, 132, INK_COLOR);
  fillBox(band, 158, 109, 190, 130, WINDOW_COLOR);
  fillBox(band, 192, 109, 215, 130, WINDOW_COLOR);
  if (t.valid) {
    snprintf(label, sizeof(label), "%d", t.day);
    drawText(band, WEEKDAYS[t.weekday], 174, CENTER, 12, 0.8f, INK_COLOR);
    drawText(band, label, 203.5f, CENTER, 15, 0.8f, INK_COLOR);
  }
}

inline void drawHands(Band &band, const WatchTime &t) {
  const float minutes = t.minute + t.second / 60.0f;
  const float hours = t.hour % 12 + minutes / 60.0f;

  drawRadial(band, hours / 12, -14, 58, 3.0f, 2.6f, INK_COLOR);
  drawRadial(band, minutes / 60, -14, 98, 2.6f, 1.8f, INK_COLOR);
  drawDisc(band, CENTER, CENTER, 6, INK_COLOR);
  drawRadial(band, t.second / 60.0f, -22, 106, 1.0f, 0.5f, SECOND_COLOR);
  drawDisc(band, CENTER, CENTER, 3.5f, SECOND_COLOR);
}

inline void drawWatch(Band &band, const WatchTime &t) {
  drawDial(band, t);
  if (t.valid) drawHands(band, t);
  else drawText(band, "NO RTC", CENTER, CENTER, 14, 0.9f, RED_COLOR);
}
