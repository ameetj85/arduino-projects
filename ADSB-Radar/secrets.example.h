// Copy this file to secrets.h in the same folder, then fill in your details.
// secrets.h is ignored by Git, so your Wi-Fi password and location stay private.
#pragma once

const char *WIFI_SSID     = "your-network-name";
const char *WIFI_PASSWORD = "your-password";

// The centre of the radar, in decimal degrees (south and west are negative).
const char  *HOME_NAME = "OHRID";        // up to 20 characters
const double HOME_LAT  = 41.1171;
const double HOME_LON  = 20.8016;

// POSIX time-zone string, including daylight-saving rules. Examples:
//   US Eastern  "EST5EDT,M3.2.0,M11.1.0"     US Pacific "PST8PDT,M3.2.0,M11.1.0"
//   UK          "GMT0BST,M3.5.0/1,M10.5.0"   India      "IST-5:30"
const char *TIME_ZONE = "CET-1CEST,M3.5.0,M10.5.0/3";

// Airports marked on the radar: code (up to 4 characters), latitude, longitude.
// Ones beyond the radar's range are skipped. Keep at least one line.
const Airport AIRPORTS[] = {
  {"OHD", 41.1800, 20.7423},
};
