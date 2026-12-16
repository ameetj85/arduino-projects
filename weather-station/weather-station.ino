#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_BME280.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>
#include <time.h>

#if __has_include("station-config.h")
#include "station-config.h"
#else
const char WIFI_SSID[] = "";
const char WIFI_PASSWORD[] = "";
const double LATITUDE = NAN;
const double LONGITUDE = NAN;
#endif

constexpr uint8_t BME_ADDRESS = 0x77;
constexpr uint8_t OLED_ADDRESS = 0x3C;
constexpr unsigned long INDOOR_INTERVAL = 5000;
constexpr unsigned long OUTDOOR_INTERVAL = 15UL * 60 * 1000;
constexpr unsigned long RETRY_INTERVAL = 60UL * 1000;
constexpr unsigned long OUTDOOR_MAX_AGE = 30UL * 60 * 1000;

Adafruit_BME280 bme;
Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool displayReady = false;
bool sensorReady = false;
bool indoorValid = false;
bool outdoorValid = false;
bool lastAttemptSucceeded = false;
float indoorTemperature, indoorHumidity, indoorPressure;
float outdoorTemperature, outdoorHumidity, outdoorWind;
unsigned long lastIndoor = 0, lastOutdoor = 0, lastAttempt = 0, lastWifiAttempt = 0;
unsigned long lastDisplay = 0;
bool attemptedOutdoor = false;

bool configured() {
  return WIFI_SSID[0] != '\0' && isfinite(LATITUDE) && isfinite(LONGITUDE) &&
         LATITUDE >= -90 && LATITUDE <= 90 && LONGITUDE >= -180 && LONGITUDE <= 180;
}

void readIndoor() {
  if (!sensorReady) {
    sensorReady = bme.begin(BME_ADDRESS, &Wire);
    if (!sensorReady) {
      indoorValid = false;
      Serial.println(F("ERROR: BME280 not found; retrying."));
      return;
    }
  }
  indoorTemperature = bme.readTemperature();
  indoorHumidity = bme.readHumidity();
  indoorPressure = bme.readPressure() / 100.0F;
  indoorValid = isfinite(indoorTemperature) && isfinite(indoorHumidity) &&
                isfinite(indoorPressure) && indoorHumidity >= 0 &&
                indoorHumidity <= 100 && indoorPressure > 0;
  if (!indoorValid) {
    sensorReady = false;
    Serial.println(F("ERROR: Invalid BME280 reading; retrying."));
    return;
  }
  Serial.printf("Indoor: %.1f C, %.1f %% RH, %.1f hPa station pressure\n",
                indoorTemperature, indoorHumidity, indoorPressure);
}

bool fetchOutdoor() {
  if (time(nullptr) < 1704067200) {
    Serial.println(F("ERROR: Waiting for network time before HTTPS."));
    return false;
  }

  WiFiClientSecure client;
  client.useBuiltinCACertBundle();
  client.setTimeout(10);
  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(10000);
  String url = "https://api.open-meteo.com/v1/forecast?latitude=";
  url += String(LATITUDE, 5);
  url += "&longitude=";
  url += String(LONGITUDE, 5);
  url += "&current=temperature_2m,relative_humidity_2m,wind_speed_10m&forecast_days=1";
  if (!http.begin(client, url)) {
    Serial.println(F("ERROR: Could not initialize weather request."));
    return false;
  }
  const int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.printf("ERROR: Weather request failed (HTTP/client code %d).\n", status);
    http.end();
    return false;
  }

  String body = http.getString();
  http.end();
  if (body.length() == 0 || body.length() > 4096) {
    Serial.println(F("ERROR: Empty or unexpectedly large weather response."));
    return false;
  }
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, body);
  if (error) {
    Serial.print(F("ERROR: Invalid weather JSON: "));
    Serial.println(error.c_str());
    return false;
  }
  JsonObject current = doc["current"];
  if (!current["temperature_2m"].is<float>() ||
      !current["relative_humidity_2m"].is<float>() ||
      !current["wind_speed_10m"].is<float>() ||
      !current["time"].is<const char *>()) {
    Serial.println(F("ERROR: Weather response missing current values."));
    return false;
  }
  const float temperature = current["temperature_2m"];
  const float humidity = current["relative_humidity_2m"];
  const float wind = current["wind_speed_10m"];
  if (!isfinite(temperature) || !isfinite(humidity) || !isfinite(wind) ||
      humidity < 0 || humidity > 100 || wind < 0) {
    Serial.println(F("ERROR: Weather response contains invalid values."));
    return false;
  }
  outdoorTemperature = temperature;
  outdoorHumidity = humidity;
  outdoorWind = wind;
  outdoorValid = true;
  lastOutdoor = millis();
  Serial.printf("Outdoor model (%s UTC): %.1f C, %.0f %% RH, %.1f km/h wind\n",
                current["time"].as<const char *>(), temperature, humidity, wind);
  return true;
}

void updateDisplay() {
  if (!displayReady) return;
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println(F("INDOOR / OUTDOOR"));
  if (indoorValid) {
    display.printf("In: %.1f C  %.0f%%\n", indoorTemperature, indoorHumidity);
    display.printf("P: %.1f hPa\n", indoorPressure);
  } else {
    display.println(F("In: sensor error"));
    display.println();
  }
  if (outdoorValid) {
    display.printf("Out: %.1f C  %.0f%%\n", outdoorTemperature, outdoorHumidity);
    display.printf("Wind: %.1f km/h\n", outdoorWind);
    display.printf("Fetched %lu min ago\n", (millis() - lastOutdoor) / 60000UL);
  } else {
    display.println(F("Out: unavailable"));
    display.println(F("Check serial status"));
  }
  display.display();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.beginTransmission(OLED_ADDRESS);
  displayReady = Wire.endTransmission() == 0 &&
                 display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS);
  if (displayReady) {
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
  } else {
    Serial.println(F("ERROR: OLED not found or allocation failed; serial only."));
  }
  readIndoor();
  lastIndoor = millis();
  if (configured()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWifiAttempt = millis();
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    Serial.println(F("Connecting to Wi-Fi..."));
  } else {
    Serial.println(F("ERROR: Configure Wi-Fi and valid coordinates in station-config.h."));
  }
  updateDisplay();
}

void loop() {
  unsigned long now = millis();
  if (now - lastIndoor >= INDOOR_INTERVAL) {
    lastIndoor = now;
    readIndoor();
  }
  if (outdoorValid && now - lastOutdoor >= OUTDOOR_MAX_AGE) {
    outdoorValid = false;
    Serial.println(F("ERROR: Outdoor data expired."));
  }
  if (configured()) {
    if (WiFi.status() != WL_CONNECTED) {
      if (now - lastWifiAttempt >= RETRY_INTERVAL) {
        Serial.println(F("ERROR: Wi-Fi disconnected; retrying."));
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        lastWifiAttempt = now;
      }
    } else if ((!attemptedOutdoor || now - lastAttempt >=
                (lastAttemptSucceeded ? OUTDOOR_INTERVAL : RETRY_INTERVAL))) {
      attemptedOutdoor = true;
      lastAttemptSucceeded = fetchOutdoor();
      lastAttempt = millis();
    }
  }
  if (millis() - lastDisplay >= 1000) {
    lastDisplay = millis();
    updateDisplay();
  }
  delay(100);
}
