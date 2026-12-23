#include "aircraft.h"
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>
#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

static constexpr float RAD = 0.017453293f;
static constexpr float EARTH_KM = 6371.0f;

bool Aircraft::emergency() const {
  return !strcmp(squawk, "7500") || !strcmp(squawk, "7600") || !strcmp(squawk, "7700");
}

Polar polarFrom(float lat1, float lon1, float lat2, float lon2) {
  float p1 = lat1 * RAD, p2 = lat2 * RAD;
  float dp = p2 - p1, dl = (lon2 - lon1) * RAD;
  float sp = sinf(dp / 2), sl = sinf(dl / 2);
  float h = sp * sp + cosf(p1) * cosf(p2) * sl * sl;
  float brg = atan2f(sinf(dl) * cosf(p2),
                     cosf(p1) * sinf(p2) - sinf(p1) * cosf(p2) * cosf(dl)) / RAD;
  if (brg < 0) brg += 360;
  return { 2 * EARTH_KM * asinf(sqrtf(fminf(1.0f, h))), brg };
}

void positionNow(const Aircraft& a, uint32_t nowMs, float& lat, float& lon) {
  lat = a.lat;
  lon = a.lon;
  if (a.onGround || a.speedKt == NO_VALUE || a.track < 0) return;
  float dt = (int32_t)(nowMs - a.fixMs) / 1000.0f;
  dt = fmaxf(0, fminf(dt, a.glider ? 5 : 60));   // gliders circle, so do not run them on
  float deg = a.speedKt * 1.852f / 3600.0f * dt / EARTH_KM / RAD;
  lat += deg * cosf(a.track * RAD);
  lon += deg * sinf(a.track * RAD) / fmaxf(0.05f, cosf(a.lat * RAD));
}

void mergeAircraft(const std::vector<Aircraft>& adsb, const std::vector<Aircraft>& ogn,
                   Source source, std::vector<Aircraft>& out) {
  out.clear();
  if (source != Source::Flarm) out = adsb;
  if (source == Source::Adsb) return;
  size_t known = out.size();
  for (const Aircraft& o : ogn) {
    Aircraft* same = nullptr;
    for (size_t i = 0; i < known && !same; i++)
      if (!strcmp(out[i].hex, o.hex)) same = &out[i];
    if (!same) {
      out.push_back(o);
      continue;
    }
    if (!same->type[0]) same->glider |= o.glider;       // ADS-B knows the type better
    if (!same->compNo[0]) strcpy(same->compNo, o.compNo);
    if (!same->reg[0]) strcpy(same->reg, o.reg);
  }
}

#ifdef ARDUINO
struct PsramAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
};
#endif

// Copies text, trimming spaces and the '@' padding some transponders send.
template <size_t N>
static void copyText(char (&dst)[N], const char* src) {
  size_t n = 0;
  while (src && (*src == ' ' || *src == '@')) src++;
  for (; src && *src && n < N - 1; src++) dst[n++] = *src;
  while (n && (dst[n - 1] == ' ' || dst[n - 1] == '@')) n--;
  dst[n] = 0;
}

static int32_t number(JsonVariantConst v) {
  return v.is<float>() ? (int32_t)lroundf(v.as<float>()) : NO_VALUE;
}

bool parseAircraft(const char* json, size_t len, uint32_t nowMs, std::vector<Aircraft>& out) {
  out.clear();
  JsonDocument filter;
  JsonObject f = filter["ac"].add<JsonObject>();
  for (const char* key : { "hex", "flight", "r", "t", "desc", "ownOp", "squawk", "category", "lat", "lon",
                           "track", "true_heading", "alt_baro", "alt_geom", "gs",
                           "baro_rate", "geom_rate", "seen_pos" })
    f[key] = true;

#ifdef ARDUINO
  static PsramAllocator psram;
  JsonDocument doc(&psram);
#else
  JsonDocument doc;
#endif
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  if (!doc["ac"].is<JsonArrayConst>()) return false;

  JsonArrayConst list = doc["ac"];
  out.reserve(list.size());
  for (JsonObjectConst j : list) {
    if (!j["lat"].is<float>() || !j["lon"].is<float>()) continue;
    float age = j["seen_pos"] | 0.0f;
    if (age > 60) continue;

    Aircraft a;
    copyText(a.hex, j["hex"]);
    copyText(a.callsign, j["flight"]);
    copyText(a.reg, j["r"]);
    copyText(a.type, j["t"]);
    copyText(a.desc, j["desc"]);
    copyText(a.owner, j["ownOp"]);
    copyText(a.squawk, j["squawk"]);
    a.glider = j["category"] == "B1" || !strcmp(a.type, "GLID");
    a.lat = j["lat"];
    a.lon = j["lon"];
    a.onGround = j["alt_baro"] == "ground";
    a.heightFt = number(j["alt_baro"]);
    a.gpsHeightFt = number(j["alt_geom"]);
    a.speedKt = number(j["gs"]);
    a.climbFpm = number(j["baro_rate"].is<float>() ? j["baro_rate"] : j["geom_rate"]);
    a.track = j["track"].is<float>() ? j["track"].as<float>()
                                     : (j["true_heading"] | NO_TRACK);
    a.fixMs = nowMs - (uint32_t)(age * 1000);
    out.push_back(a);
  }
  return true;
}
