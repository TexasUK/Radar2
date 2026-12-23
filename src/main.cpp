// Aircraft radar for the Guition ESP32-4848S040. Settings are in include/config.h.
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include "board.h"
#include "config.h"
#include "feed.h"
#include "ogn.h"
#include "route.h"
#include "ui.h"
#include "weather.h"

#ifndef SHOW_AIRFIELDS          // lets a config.h from the first version still work
#define SHOW_AIRFIELDS true
#endif

// data/airfields.bin, built into the program
extern const uint8_t airfieldsStart[] asm("_binary_data_airfields_bin_start");
extern const uint8_t airfieldsEnd[] asm("_binary_data_airfields_bin_end");

static const float RANGES[] = RANGE_STEPS_KM;
static constexpr int RANGE_COUNT = sizeof RANGES / sizeof RANGES[0];

static Board lcd;
static LGFX_Sprite canvas(&lcd);
static Preferences prefs;

static std::vector<Aircraft> fromAdsb, fromOgn, aircraft;     // the last is what is shown
static Source source = Source::Both;
static int rangeIndex = 0;
enum class Screen : uint8_t { Radar, Details, Weather };
static Screen screen = Screen::Radar;
static Aircraft selected;
static uint32_t selectedSeenMs = 0;

static void setRange(int index) {
  index = constrain(index, 0, RANGE_COUNT - 1);
  if (index == rangeIndex) return;
  rangeIndex = index;
  prefs.putFloat("range", RANGES[index]);
  feedSetRange(RANGES[index]);
  ognSetRange(RANGES[index]);
}

static void nextSource() {
  source = source == Source::Both ? Source::Adsb : source == Source::Adsb ? Source::Flarm : Source::Both;
  prefs.putUChar("source", (uint8_t)source);
  feedEnable(source != Source::Flarm);
  ognEnable(source != Source::Adsb);
  mergeAircraft(fromAdsb, fromOgn, source, aircraft);
}

static void onTap(int x, int y) {
  if (screen == Screen::Weather) return;
  if (screen == Screen::Details) {
    screen = Screen::Radar;
    return;
  }
  char hex[8];
  switch (radarHit(x, y, hex)) {
    case Hit::SwitchSource: nextSource(); break;
    case Hit::ZoomIn:  setRange(rangeIndex - 1); break;
    case Hit::ZoomOut: setRange(rangeIndex + 1); break;
    case Hit::Plane:
      for (const Aircraft& a : aircraft) {
        if (strcmp(a.hex, hex)) continue;
        selected = a;
        selectedSeenMs = millis();
        screen = Screen::Details;
        break;
      }
      break;
    case Hit::Nothing: break;
  }
}

// A left swipe opens the weather from the radar and a right swipe goes back.
static void onSwipe(bool left) {
  if (screen == Screen::Details) screen = Screen::Radar;      // any touch leaves the details
  else screen = left ? Screen::Weather : Screen::Radar;
}

struct Gesture { enum Kind : uint8_t { Tap, SwipeLeft, SwipeRight } kind; int16_t x, y; };
static QueueHandle_t gestures;

// Reports a swipe as soon as a finger has moved far enough sideways, or a tap
// when it lifts without having moved much.
static void pollTouch() {
  static constexpr int SWIPE_PX = 45, TAP_PX = 30;
  static bool down = false, swiped = false;
  static int startX, startY, moved;
  static uint32_t lastDownMs = 0;
  auto report = [](Gesture::Kind kind) {
    Gesture g { kind, (int16_t)startX, (int16_t)startY };
    xQueueSend(gestures, &g, 0);
  };
  int32_t x, y;
  if (lcd.getTouch(&x, &y)) {
    lastDownMs = millis();
    if (!down) {
      down = true;
      swiped = false;
      startX = x;
      startY = y;
      moved = 0;
    }
    int dx = x - startX, dy = y - startY;
    moved = max(moved, (int)max(abs(dx), abs(dy)));
    if (!swiped && abs(dx) >= SWIPE_PX && 2 * abs(dx) > 3 * abs(dy)) {
      swiped = true;
      report(dx < 0 ? Gesture::SwipeLeft : Gesture::SwipeRight);
    }
  } else if (down && millis() - lastDownMs > 60) {   // ignore momentary drop-outs
    down = false;
    if (!swiped && moved <= TAP_PX) report(Gesture::Tap);
  }
}

// Runs apart from the drawing, which is too slow to catch a quick flick.
static void touchTask(void*) {
  for (;;) {
    pollTouch();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void handleGestures() {
  Gesture g;
  while (xQueueReceive(gestures, &g, 0)) {
    if (g.kind == Gesture::Tap) onTap(g.x, g.y);
    else onSwipe(g.kind == Gesture::SwipeLeft);
  }
}

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setRotation(SCREEN_ROTATION);
  lcd.setBrightness(BRIGHTNESS);

  canvas.setColorDepth(16);
  canvas.setPsram(true);
  if (!canvas.createSprite(480, 480)) {
    lcd.setFont(&fonts::DejaVu18);
    lcd.drawString("PSRAM not found: check platformio.ini", 20, 230);
    while (true) delay(1000);
  }

  prefs.begin("radar");
  float saved = prefs.getFloat("range", DEFAULT_RANGE_KM);
  for (int i = 0; i < RANGE_COUNT; i++)
    if (fabsf(RANGES[i] - saved) < fabsf(RANGES[rangeIndex] - saved)) rangeIndex = i;

  uint8_t s = prefs.getUChar("source", (uint8_t)Source::Both);
  source = s <= (uint8_t)Source::Both ? (Source)s : Source::Both;

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  feedBegin(source != Source::Flarm, RANGES[rangeIndex]);
  ognBegin(source != Source::Adsb, RANGES[rangeIndex]);
  routeBegin();
  weatherBegin();
  gestures = xQueueCreate(8, sizeof(Gesture));
  xTaskCreatePinnedToCore(touchTask, "touch", 4096, nullptr, 2, nullptr, 1);   // above loop()
}

void loop() {
  handleGestures();

  bool changed = feedTake(fromAdsb);
  changed |= ognTake(fromOgn);
  if (changed) {
    mergeAircraft(fromAdsb, fromOgn, source, aircraft);
    for (const Aircraft& a : aircraft) {
      if (strcmp(a.hex, selected.hex)) continue;
      if (a.fixMs != selected.fixMs) selectedSeenMs = millis();
      selected = a;
      break;
    }
  }

  uint32_t now = millis();
  uint32_t good = source == Source::Flarm ? ognLastHeardMs() : feedLastGoodMs();
  if (screen == Screen::Weather) {
    Weather w = weatherNow();
    drawWeather(canvas, w, millis());      // after weatherNow, so never earlier than its time stamp
  } else if (screen == Screen::Details) {
    // Allow a few missed polls before calling it lost.
    int32_t unseen = (int32_t)(now - selectedSeenMs) / 1000;
    Route route;
    if (!selected.fromOgn) route = routeFor(selected.callsign);
    drawDetails(canvas, selected, route, HOME_LAT, HOME_LON, unseen > (selected.fromOgn ? 40 : 20) ? unseen : 0, now);
  } else {
    const uint32_t turn = SWEEP_SECONDS * 1000;
    RadarInfo info;
    info.rangeKm = RANGES[rangeIndex];
    info.homeLat = HOME_LAT;
    info.homeLon = HOME_LON;
    info.sweepDeg = (now % turn) * 360.0f / turn;
    info.showGround = SHOW_ON_GROUND;
    info.mode = source;
    info.airfields = SHOW_AIRFIELDS ? (const Airfield*)airfieldsStart : nullptr;
    info.airfieldCount = (airfieldsEnd - airfieldsStart) / sizeof(Airfield);
    info.canZoomIn = rangeIndex > 0;
    info.canZoomOut = rangeIndex < RANGE_COUNT - 1;
    info.message = WiFi.status() != WL_CONNECTED ? "Connecting to Wi-Fi"
                   : !good                       ? "Waiting for aircraft data"
                                                 : nullptr;
    static char credit[32];
    snprintf(credit, sizeof credit, "%s%s%s", source == Source::Flarm ? "" : feedSource(),
             source == Source::Both ? " + " : "", source == Source::Adsb ? "" : "glidernet.org");
    info.source = credit;
    info.dataAgeS = good ? (int32_t)(now - good) / 1000 : 0;
    drawRadar(canvas, aircraft, info, now);
  }
  canvas.pushSprite(0, 0);
  delay(1);
}
