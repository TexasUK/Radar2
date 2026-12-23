#include "weather.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

const char* weatherText(int code) {
  switch (code) {
    case 0:  return "Clear sky";
    case 1:  return "Mainly clear";
    case 2:  return "Partly cloudy";
    case 3:  return "Overcast";
    case 45: return "Fog";
    case 48: return "Freezing fog";
    case 51: return "Light drizzle";
    case 53: return "Drizzle";
    case 55: return "Heavy drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: case 67: return "Freezing rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: return "Light showers";
    case 81: return "Showers";
    case 82: return "Heavy showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Thunder and hail";
  }
  return "Not known";
}

// "2026-12-23T08:04" -> "08:04"
static void clockPart(char (&dst)[6], const char* iso) {
  snprintf(dst, sizeof dst, "%s", strlen(iso) >= 16 ? iso + 11 : "");
}

bool parseWeather(const char* json, size_t len, Weather& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  JsonObjectConst c = doc["current"], d = doc["daily"];
  if (!c["temperature_2m"].is<float>()) return false;

  Weather w;
  w.valid = true;
  w.temp       = c["temperature_2m"];
  w.feels      = c["apparent_temperature"] | NAN;
  w.dewPoint   = c["dew_point_2m"] | NAN;
  w.humidity   = c["relative_humidity_2m"] | NAN;
  w.cloud      = c["cloud_cover"] | NAN;
  w.pressure   = c["pressure_msl"] | NAN;
  w.wind       = c["wind_speed_10m"] | NAN;
  w.gust       = c["wind_gusts_10m"] | NAN;
  w.windFrom   = c["wind_direction_10m"] | NAN;
  w.visibility = c["visibility"] | NAN;
  w.code       = c["weather_code"] | -1;
  w.day        = (c["is_day"] | 1) != 0;
  clockPart(w.sunrise, d["sunrise"][0] | "");
  clockPart(w.sunset, d["sunset"][0] | "");
  for (int i = 0; i < Weather::DAYS; i++) {
    ForecastDay& f = w.days[i];
    snprintf(f.date, sizeof f.date, "%s", d["time"][i] | "");
    f.code       = d["weather_code"][i] | -1;
    f.high       = d["temperature_2m_max"][i] | NAN;
    f.low        = d["temperature_2m_min"][i] | NAN;
    f.rainChance = d["precipitation_probability_max"][i] | NAN;
  }
  out = w;
  return true;
}

#ifdef ARDUINO
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "settings.h"

static constexpr uint32_t REFRESH_MS = 15 * 60000, RETRY_MS = 30000;

static Weather latest;
static Home latestHome;                  // where `latest` is for
static bool asked = false, busy = false;
static uint32_t triedMs = 0;
static SemaphoreHandle_t lock;
static TaskHandle_t task;

static bool fetch(const Home& home, Weather& w) {
  if (WiFi.status() != WL_CONNECTED) return false;
  // Two decimals place it within about 1 km, which is as fine as the forecast.
  char url[640];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
           "&current=temperature_2m,relative_humidity_2m,dew_point_2m,apparent_temperature,is_day,weather_code,"
           "cloud_cover,pressure_msl,wind_speed_10m,wind_direction_10m,wind_gusts_10m,visibility"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
           "&wind_speed_unit=kn&timezone=auto&forecast_days=%d",
           (double)home.lat, (double)home.lon, Weather::DAYS);
  WiFiClientSecure client;
  client.setInsecure();                  // public data, no login: certificate not checked
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  http.setUserAgent("esp32-aircraft-radar/1.2");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    String body = http.getString();
    ok = parseWeather(body.c_str(), body.length(), w);
  }
  http.end();
  Serial.printf("weather: HTTP %d, %s\n", code, ok ? "ok" : "no usable reply");
  return ok;
}

static void weatherTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    Weather w;
    Home home = homeNow();
    bool ok = fetch(home, w);
    xSemaphoreTake(lock, portMAX_DELAY);
    triedMs = millis();
    latestHome = home;
    if (ok) {
      latest = w;
      latest.fetchedMs = triedMs;
    }
    latest.failed = !ok;
    busy = false;
    xSemaphoreGive(lock);
  }
}

void weatherBegin() {
  lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(weatherTask, "weather", 10240, nullptr, 1, &task, 0);
}

Weather weatherNow() {
  Home home = homeNow();
  xSemaphoreTake(lock, portMAX_DELAY);
  if (!busy && asked && !latestHome.sameSpot(home)) {       // the location has been changed
    latest = Weather();
    asked = false;
  }
  if (!busy && home.set && (!asked || millis() - triedMs > (latest.failed ? RETRY_MS : REFRESH_MS))) {
    asked = busy = true;
    xTaskNotifyGive(task);
  }
  Weather w = latest;
  xSemaphoreGive(lock);
  return w;
}
#endif
