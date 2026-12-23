#include "route.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "aircraft.h"

bool hasRoute(const char* c) {
  return isalpha((uint8_t)c[0]) && isalpha((uint8_t)c[1]) && isalpha((uint8_t)c[2]) && isdigit((uint8_t)c[3]);
}

bool Route::plausibleAt(float lat, float lon) const {
  float direct = polarFrom(fromLat, fromLon, toLat, toLon).km;
  float via = polarFrom(fromLat, fromLon, lat, lon).km + polarFrom(lat, lon, toLat, toLon).km;
  return via < direct * 1.2f + 150;
}

// Copies UTF-8 as plain ASCII, since the display fonts have no accents.
static void toAscii(char* dst, size_t n, const char* src) {
  static const char LATIN1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  size_t k = 0;
  while (src && *src && k < n - 1) {
    uint8_t c = *src++;
    if (c < 0x80) { dst[k++] = c; continue; }
    uint8_t d = (uint8_t)*src;
    while (((uint8_t)*src & 0xC0) == 0x80) src++;
    dst[k++] = c == 0xC3 && d >= 0x80 && d < 0xC0 ? LATIN1[d - 0x80] : '?';
  }
  dst[k] = 0;
}

static void place(JsonObjectConst a, char (&name)[36], float& lat, float& lon) {
  char town[28];
  const char* t = a["municipality"] | "";
  toAscii(town, sizeof town, t[0] ? t : (a["name"] | ""));
  snprintf(name, sizeof name, "%s (%s)", town, a["iata_code"] | (a["icao_code"] | "?"));
  lat = a["latitude"] | 0.0f;
  lon = a["longitude"] | 0.0f;
}

bool parseRoute(const char* json, size_t len, Route& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  JsonObjectConst r = doc["response"]["flightroute"];
  if (!r["origin"].is<JsonObjectConst>() || !r["destination"].is<JsonObjectConst>()) return false;
  toAscii(out.airline, sizeof out.airline, r["airline"]["name"] | "");
  place(r["origin"], out.from, out.fromLat, out.fromLon);
  place(r["destination"], out.to, out.toLat, out.toLon);
  return true;
}

#ifdef ARDUINO
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

// Answers are kept only in RAM: the route data's owners do not allow it to be
// copied into other databases, and it changes with the timetable anyway.
static constexpr int CACHE = 24;
static Route cache[CACHE];
static uint32_t failedAt[CACHE];
static int nextSlot = 0;
static SemaphoreHandle_t lock;
static TaskHandle_t task;

static Route::State fetch(Route& r) {
  if (WiFi.status() != WL_CONNECTED) return Route::Failed;
  WiFiClientSecure client;
  client.setInsecure();                  // public data, no login: certificate not checked
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  http.setUserAgent("esp32-aircraft-radar/1.1");
  if (!http.begin(client, String("https://api.adsbdb.com/v0/callsign/") + r.callsign)) return Route::Failed;
  int code = http.GET();
  Route::State state = Route::Failed;
  if (code == HTTP_CODE_OK) {
    String body = http.getString();
    state = parseRoute(body.c_str(), body.length(), r) ? Route::Found : Route::Unknown;
  } else if (code == HTTP_CODE_NOT_FOUND || code == HTTP_CODE_BAD_REQUEST) {
    state = Route::Unknown;
  }
  http.end();
  Serial.printf("route %s: HTTP %d %s\n", r.callsign, code, r.to);
  return state;
}

static void routeTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    for (int i = 0; i < CACHE; i++) {
      xSemaphoreTake(lock, portMAX_DELAY);
      Route r = cache[i];
      xSemaphoreGive(lock);
      if (r.state != Route::Looking) continue;
      r.state = fetch(r);
      xSemaphoreTake(lock, portMAX_DELAY);
      if (!strcmp(cache[i].callsign, r.callsign)) {
        cache[i] = r;
        failedAt[i] = millis();
      }
      xSemaphoreGive(lock);
    }
  }
}

void routeBegin() {
  lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(routeTask, "route", 10240, nullptr, 1, &task, 0);
}

Route routeFor(const char* callsign) {
  Route r;
  if (!hasRoute(callsign)) {
    r.state = Route::Unknown;
    return r;
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  int i = 0;
  while (i < CACHE && strcmp(cache[i].callsign, callsign)) i++;
  if (i == CACHE) {
    i = nextSlot;
    nextSlot = (nextSlot + 1) % CACHE;
    cache[i] = Route();
    strlcpy(cache[i].callsign, callsign, sizeof cache[i].callsign);
  }
  bool retry = cache[i].state == Route::Failed && millis() - failedAt[i] > 15000;
  if (cache[i].state == Route::NotAsked || retry) {
    cache[i].state = Route::Looking;
    xTaskNotifyGive(task);
  }
  r = cache[i];
  xSemaphoreGive(lock);
  return r;
}
#endif
