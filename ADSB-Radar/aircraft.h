// Aircraft data: the record we keep for each contact, the distance/bearing
// maths, and the parser for the ADS-B server's JSON reply.
#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

constexpr int MAX_AIRCRAFT = 150;         // the nearest ones win if there are more
constexpr int32_t ALT_UNKNOWN = INT32_MIN;
constexpr float MAX_POSITION_AGE_S = 60;  // ignore positions older than this

struct Aircraft {
  uint32_t id;         // ICAO 24-bit address
  char callsign[9];    // falls back to registration, then to the ICAO address
  char type[5];        // ICAO type designator: A320, B738, ...
  float lat, lon;
  int32_t altitudeFt;  // barometric; 0 on the ground; ALT_UNKNOWN if not sent
  int speedKt;         // ground speed; -1 if not sent
  float distanceKm;    // from home
  float bearing;       // from home, degrees clockwise from true north
};

struct AircraftList {
  Aircraft items[MAX_AIRCRAFT];
  int count = 0;
};

struct RadarConfig {
  const char *homeName;
  double homeLat, homeLon;
  float rangeKm;
  uint32_t sweepMs;  // time for one revolution
  bool showGround;
};

// A fixed landmark drawn on the dial (listed in secrets.h).
struct Airport {
  const char *code;  // up to 4 characters, e.g. "JFK"
  double lat, lon;
};

// Great-circle distance and initial bearing from home to a position.
inline void locate(double lat0, double lon0, double lat, double lon,
                   float &distanceKm, float &bearing) {
  constexpr double RAD = M_PI / 180.0;
  const double p0 = lat0 * RAD, p1 = lat * RAD, dLon = (lon - lon0) * RAD;
  const double sLat = sin((p1 - p0) / 2), sLon = sin(dLon / 2);
  const double h = sLat * sLat + cos(p0) * cos(p1) * sLon * sLon;
  distanceKm = 2 * 6371.0088 * asin(std::min(1.0, sqrt(h)));
  const double b = atan2(sin(dLon) * cos(p1),
                         cos(p0) * sin(p1) - sin(p0) * cos(p1) * cos(dLon)) / RAD;
  bearing = fmod(b + 360.0, 360.0);
}

// Copies text up to the first space, so padded callsigns come out trimmed.
inline void copyWord(char *dst, size_t size, const char *src) {
  size_t n = 0;
  while (src && src[n] > ' ' && n + 1 < size) {
    dst[n] = src[n];
    n++;
  }
  dst[n] = '\0';
}

// Parses a "readsb" style reply ({"ac":[...]}), as sent by adsb.lol and adsb.fi.
// Fills `out`, nearest first. Returns nullptr on success or an error message.
// The caller supplies `doc` so that it can choose which memory it uses.
inline const char *parseAircraft(const char *json, size_t length, JsonDocument &doc,
                                 const RadarConfig &cfg, AircraftList &out) {
  JsonDocument filter;
  for (const char *key : {"hex", "flight", "r", "t", "lat", "lon", "alt_baro",
                          "alt_geom", "gs", "seen_pos"})
    filter["ac"][0][key] = true;

  const DeserializationError err =
      deserializeJson(doc, json, length, DeserializationOption::Filter(filter));
  if (err) return err.c_str();
  if (!doc["ac"].is<JsonArray>()) return "reply has no aircraft list";

  out.count = 0;
  for (JsonObject a : doc["ac"].as<JsonArray>()) {
    if (!a["lat"].is<float>() || !a["lon"].is<float>()) continue;
    if ((a["seen_pos"] | 0.0f) > MAX_POSITION_AGE_S) continue;

    const bool onGround = a["alt_baro"] == "ground";
    if (onGround && !cfg.showGround) continue;

    Aircraft c = {};
    c.lat = a["lat"].as<double>();
    c.lon = a["lon"].as<double>();
    locate(cfg.homeLat, cfg.homeLon, a["lat"].as<double>(), a["lon"].as<double>(),
           c.distanceKm, c.bearing);
    if (c.distanceKm > cfg.rangeKm) continue;

    // Addresses that are not real ICAO ones start with '~'; keep them distinct.
    const char *hex = a["hex"] | "";
    c.id = hex[0] == '~' ? strtoul(hex + 1, nullptr, 16) | 0x1000000
                         : strtoul(hex, nullptr, 16);

    copyWord(c.callsign, sizeof c.callsign, a["flight"] | "");
    if (!c.callsign[0]) copyWord(c.callsign, sizeof c.callsign, a["r"] | "");
    if (!c.callsign[0]) copyWord(c.callsign, sizeof c.callsign, hex);
    copyWord(c.type, sizeof c.type, a["t"] | "");

    c.altitudeFt = onGround ? 0 : a["alt_baro"] | (a["alt_geom"] | ALT_UNKNOWN);
    c.speedKt = a["gs"].is<float>() ? (int)lroundf(a["gs"].as<float>()) : -1;

    if (out.count < MAX_AIRCRAFT) {
      out.items[out.count++] = c;
    } else {
      Aircraft *farthest = std::max_element(
          out.items, out.items + out.count,
          [](const Aircraft &x, const Aircraft &y) { return x.distanceKm < y.distanceKm; });
      if (c.distanceKm < farthest->distanceKm) *farthest = c;
    }
  }

  std::sort(out.items, out.items + out.count, [](const Aircraft &x, const Aircraft &y) {
    return x.distanceKm < y.distanceKm;
  });
  return nullptr;
}
