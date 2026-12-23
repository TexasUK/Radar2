#include "feed.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include "config.h"
#include "settings.h"

struct Feed { const char* name; const char* url; };   // url takes lat, lon, nautical miles
static const Feed SOURCES[] = {
  { "adsb.fi",  "https://opendata.adsb.fi/api/v3/lat/%.4f/lon/%.4f/dist/%d" },
  { "adsb.lol", "https://api.adsb.lol/v2/point/%.4f/%.4f/%d" },
};
static constexpr int SOURCE_COUNT = sizeof SOURCES / sizeof SOURCES[0];
static constexpr uint32_t MIN_GAP_MS = 1500, MAX_BACKOFF_MS = 60000;

static SemaphoreHandle_t lock;
static TaskHandle_t task;
static std::vector<Aircraft> latest;
static bool fresh = false;
static volatile bool enabled;
static volatile float range;
static volatile uint32_t lastGood = 0;
static volatile int source = 0;

// Collects a reply of any length in PSRAM.
class PsramSink : public Stream {
 public:
  char* data = nullptr;
  size_t len = 0;
  size_t write(const uint8_t* p, size_t n) override {
    if (len + n > cap) {
      size_t want = (len + n) * 3 / 2 + 32768;
      if (want > 3 * 1024 * 1024) return 0;
      char* d = (char*)heap_caps_realloc(data, want, MALLOC_CAP_SPIRAM);
      if (!d) return 0;
      data = d;
      cap = want;
    }
    memcpy(data + len, p, n);
    len += n;
    return n;
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

 private:
  size_t cap = 0;
};

static bool fetch() {
  static WiFiClientSecure client;
  static HTTPClient http;
  static PsramSink body;                     // keeps its buffer between polls
  static int connectedTo = -1;

  client.setInsecure();                      // public data, no login: certificate not checked
  if (connectedTo != source) client.stop();
  connectedTo = source;

  int nm = constrain((int)ceilf(range / 1.852f) + 1, 1, 250);
  Home home = homeNow();
  char url[128];
  snprintf(url, sizeof url, SOURCES[source].url, (double)home.lat, (double)home.lon, nm);

  http.setReuse(true);
  http.setConnectTimeout(8000);
  http.setTimeout(10000);
  http.setUserAgent("esp32-aircraft-radar/1.0");
  if (!http.begin(client, url)) return false;

  int code = http.GET();
  body.len = 0;
  int got = code == HTTP_CODE_OK ? http.writeToStream(&body) : -1;
  http.end();
  if (got <= 0) {
    Serial.printf("%s: HTTP %d, body %d\n", SOURCES[source].name, code, got);
    client.stop();
    return false;
  }

  std::vector<Aircraft> list;
  if (!parseAircraft(body.data, body.len, millis(), list)) {
    Serial.printf("%s: could not read the reply (%u bytes)\n", SOURCES[source].name, (unsigned)body.len);
    return false;
  }
  Serial.printf("%s: %u aircraft, %u bytes\n", SOURCES[source].name, (unsigned)list.size(), (unsigned)body.len);

  xSemaphoreTake(lock, portMAX_DELAY);
  latest.swap(list);
  fresh = true;
  xSemaphoreGive(lock);
  lastGood = max<uint32_t>(1, millis());
  return true;
}

static void feedTask(void*) {
  int failures = 0;
  for (;;) {
    if (!enabled || WiFi.status() != WL_CONNECTED || !homeNow().set) {
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }
    uint32_t wait;
    if (fetch()) {
      failures = 0;
      wait = POLL_INTERVAL_MS;
    } else {
      // Try the other feed after two failures, slowing down as they mount up.
      failures++;
      if (failures % 2 == 0) source = (source + 1) % SOURCE_COUNT;
      wait = min<uint32_t>((uint32_t)POLL_INTERVAL_MS << min(failures - 1, 4), MAX_BACKOFF_MS);
    }
    // A range change wakes the task early, but never sooner than the feeds allow.
    vTaskDelay(pdMS_TO_TICKS(MIN_GAP_MS));
    if (wait > MIN_GAP_MS) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(failures ? wait : wait - MIN_GAP_MS));
  }
}

void feedBegin(bool on, float rangeKm) {
  enabled = on;
  range = rangeKm;
  lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(feedTask, "feed", 12288, nullptr, 1, &task, 0);
}

void feedEnable(bool on) {
  enabled = on;
  xTaskNotifyGive(task);
}

void feedSetRange(float rangeKm) {
  range = rangeKm;
  xTaskNotifyGive(task);
}

bool feedTake(std::vector<Aircraft>& out) {
  bool got = false;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (fresh) {
    out.swap(latest);
    fresh = false;
    got = true;
  }
  xSemaphoreGive(lock);
  return got;
}

uint32_t feedLastGoodMs() { return lastGood; }
const char* feedSource() { return SOURCES[source].name; }
