#include "ogn.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <time.h>
#include "ogn_parse.h"
#include "settings.h"

static constexpr char DB_FILE[] = "/gliders.bin";
static constexpr uint32_t DB_MAGIC = 0x31444C47;              // "GLD1"
static constexpr uint32_t DB_MAX_AGE_S = 7 * 24 * 3600;
static constexpr size_t DB_MAX = 60000;
static constexpr uint32_t FORGET_MS = 90000;

struct DbHeader { uint32_t magic, count, savedAt; };

static SemaphoreHandle_t lock;
static std::vector<Aircraft> latest;
static bool fresh = false;
static volatile bool enabled;
static volatile float range;
static volatile uint32_t lastHeard = 0;

static GliderRecord* db = nullptr;
static size_t dbCount = 0;
static uint32_t dbSavedAt = 0;

static uint32_t clockNow() {              // 0 until the time has been set
  time_t t = time(nullptr);
  return t > 1700000000 ? (uint32_t)t : 0;
}

// ------------------------------------------------- glider names and privacy

static const GliderRecord* findGlider(uint32_t id) {
  const GliderRecord* end = db + dbCount;
  const GliderRecord* r = std::lower_bound((const GliderRecord*)db, end, id, [](const GliderRecord& a, uint32_t v) { return a.id < v; });
  return r != end && r->id == id ? r : nullptr;
}

static void loadDb() {
  File f = LittleFS.open(DB_FILE, "r");
  DbHeader h;
  if (!f || f.read((uint8_t*)&h, sizeof h) != sizeof h || h.magic != DB_MAGIC ||
      !h.count || h.count > DB_MAX || f.size() != sizeof h + h.count * sizeof(GliderRecord)) return;
  size_t bytes = h.count * sizeof(GliderRecord);
  GliderRecord* d = (GliderRecord*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  if (!d) return;
  if (f.read((uint8_t*)d, bytes) != bytes) {
    heap_caps_free(d);
    return;
  }
  db = d;
  dbCount = h.count;
  dbSavedAt = h.savedAt;
  Serial.printf("glider list: %u from flash\n", (unsigned)dbCount);
}

// Turns the downloaded text into records as it arrives.
class DbSink : public Stream {
 public:
  GliderRecord* data = (GliderRecord*)heap_caps_malloc(DB_MAX * sizeof(GliderRecord), MALLOC_CAP_SPIRAM);
  size_t count = 0;
  ~DbSink() { heap_caps_free(data); }
  size_t write(const uint8_t* p, size_t n) override {
    for (size_t i = 0; i < n; i++) {
      if (p[i] != '\n') {
        if (len < sizeof line - 1) line[len++] = p[i];
        continue;
      }
      line[len] = 0;
      len = 0;
      if (data && count < DB_MAX && parseGliderLine(line, data[count])) count++;
    }
    return n;
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

 private:
  char line[160];
  size_t len = 0;
};

static int download(WiFiClient& client, const char* url, DbSink& sink) {
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  http.setUserAgent("esp32-aircraft-radar/1.1");
  if (!http.begin(client, url)) return -1;
  int code = http.GET();
  int got = code == HTTP_CODE_OK ? http.writeToStream(&sink) : -1;
  http.end();
  Serial.printf("glider list: HTTP %d, %d bytes, %u entries\n", code, got, (unsigned)sink.count);
  return got;
}

static bool refreshDb() {
  DbSink sink;
  WiFiClient plain;
  if (download(plain, "http://ddb.glidernet.org/download/", sink) <= 0) {
    WiFiClientSecure secure;
    secure.setInsecure();
    sink.count = 0;
    if (download(secure, "https://ddb.glidernet.org/download/", sink) <= 0) return false;
  }
  if (sink.count < 1000) return false;                    // not the real list

  std::sort(sink.data, sink.data + sink.count,
            [](const GliderRecord& a, const GliderRecord& b) { return a.id < b.id; });
  std::swap(db, sink.data);
  dbCount = sink.count;
  dbSavedAt = clockNow();

  // Written in small pieces, because the display stutters during flash writes.
  LittleFS.remove(DB_FILE);
  File f = LittleFS.open(DB_FILE, "w");
  DbHeader h { DB_MAGIC, (uint32_t)dbCount, dbSavedAt };
  bool ok = f && f.write((uint8_t*)&h, sizeof h) == sizeof h;
  static uint8_t piece[4096];                             // flash cannot be written straight from PSRAM
  const uint8_t* p = (const uint8_t*)db;
  for (size_t left = dbCount * sizeof(GliderRecord); ok && left;) {
    size_t n = std::min(left, sizeof piece);
    memcpy(piece, p, n);
    ok = f.write(piece, n) == n;
    p += n;
    left -= n;
    vTaskDelay(pdMS_TO_TICKS(15));
  }
  f.close();
  if (!ok) LittleFS.remove(DB_FILE);
  Serial.printf("glider list: %s\n", ok ? "saved to flash" : "could not be saved");
  return true;
}

// ------------------------------------------------------------ live positions

static std::vector<Aircraft> live;                        // used only by the task

static void handleLine(const char* line) {
  lastHeard = std::max<uint32_t>(1, millis());            // the server's "#" lines count too
  OgnReport r;
  if (!parseOgnLine(line, r) || !applyGliderRecord(findGlider(r.id), r.plane)) return;

  uint32_t age = 1;
  if (uint32_t t = clockNow()) {
    age = (t % 86400 + 86400 - r.secondOfDay) % 86400;
    if (age > 86400 - 10) age = 0;                        // sender's clock is a little ahead
    if (age * 1000 > FORGET_MS) return;
  }
  r.plane.fixMs = millis() - age * 1000;

  for (Aircraft& a : live) {
    if (strcmp(a.hex, r.plane.hex)) continue;
    if ((int32_t)(r.plane.fixMs - a.fixMs) < -1500) return;     // an older report by another route
    if (r.plane.track < 0) r.plane.track = a.track;
    a = r.plane;
    return;
  }
  if (live.size() < 400) live.push_back(r.plane);
}

static void publish() {
  uint32_t now = millis();
  live.erase(std::remove_if(live.begin(), live.end(), [&](const Aircraft& a) {
    return (int32_t)(now - a.fixMs) > (int32_t)FORGET_MS;
  }), live.end());
  xSemaphoreTake(lock, portMAX_DELAY);
  latest = live;
  fresh = true;
  xSemaphoreGive(lock);
}

static void listen() {
  WiFiClient client;
  if (!client.connect("aprs.glidernet.org", 14580, 8000)) {
    Serial.println("glider network: could not connect");
    return;
  }
  float filterKm = range;
  Home home = homeNow();
  uint8_t mac[6];
  WiFi.macAddress(mac);
  client.printf("user RDR%02X%02X%02X pass -1 vers aircraft-radar 1.1 filter r/%.4f/%.4f/%d\r\n",
                mac[3], mac[4], mac[5], (double)home.lat, (double)home.lon, (int)ceilf(filterKm));

  static char line[512];
  size_t len = 0;
  uint32_t heard = millis(), published = 0, keptAlive = millis();
  while (enabled && client.connected() && millis() - heard < 70000) {
    static uint8_t buf[1024];
    int n = client.available() ? client.read(buf, sizeof buf) : 0;
    for (int i = 0; i < n; i++) {
      if (buf[i] == '\n') {
        line[len] = 0;
        len = 0;
        handleLine(line);
      } else if (buf[i] != '\r' && len < sizeof line - 1) {
        line[len++] = buf[i];
      }
    }
    if (n > 0) heard = millis();
    Home h = homeNow();
    if (range != filterKm || !h.sameSpot(home)) {
      filterKm = range;
      home = h;
      client.printf("#filter r/%.4f/%.4f/%d\r\n", (double)home.lat, (double)home.lon, (int)ceilf(filterKm));
    }
    if (millis() - keptAlive > 240000) {
      keptAlive = millis();
      client.print("#keepalive\r\n");
    }
    if (millis() - published > 1000) {
      published = millis();
      publish();
    }
    if (n <= 0) vTaskDelay(pdMS_TO_TICKS(50));
  }
  client.stop();
}

static void ognTask(void*) {
  LittleFS.begin(true);                                   // formats the storage the first time
  loadDb();
  uint32_t retryDbAt = 0;
  for (;;) {
    if (!enabled || WiFi.status() != WL_CONNECTED || !homeNow().set) {
      if (!enabled && !live.empty()) {
        live.clear();
        publish();
      }
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }
    for (int i = 0; i < 50 && !clockNow(); i++) vTaskDelay(pdMS_TO_TICKS(100));
    bool old = !db || (clockNow() && clockNow() - dbSavedAt > DB_MAX_AGE_S);
    if (old && (int32_t)(millis() - retryDbAt) >= 0) {
      if (!refreshDb()) retryDbAt = millis() + 3600000;   // carry on, and try again in an hour
    }
    listen();
    for (int i = 0; i < 50 && enabled; i++) vTaskDelay(pdMS_TO_TICKS(100));   // before reconnecting
  }
}

void ognBegin(bool on, float rangeKm) {
  enabled = on;
  range = rangeKm;
  lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(ognTask, "ogn", 12288, nullptr, 1, nullptr, 0);
}

void ognEnable(bool on) { enabled = on; }
void ognSetRange(float rangeKm) { range = rangeKm; }
uint32_t ognLastHeardMs() { return lastHeard; }

bool ognTake(std::vector<Aircraft>& out) {
  xSemaphoreTake(lock, portMAX_DELAY);
  bool got = fresh;
  if (got) out.swap(latest);
  fresh = false;
  xSemaphoreGive(lock);
  return got;
}
