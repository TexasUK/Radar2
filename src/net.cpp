#include "net.h"
#include <Arduino.h>
#include <WiFi.h>
#include <algorithm>

static constexpr uint32_t SETTLE_MS = 300, REJOIN_MS = 30000, TRY_MS = 20000, SCAN_MS = 15000;

enum class Mode : uint8_t { Normal, Scanning, Paused, Trying };
static Mode mode = Mode::Normal;
static WifiLogin target;                       // the network being joined
static uint32_t joinAt = 0, joinedAt = 0, startedAt = 0, upAt = 0, scanTriedAt = 0;
static bool joinDue = false;
static TryState result = TryState::Idle;

// Set by the Wi-Fi event task
static volatile bool gotIp = false, dropped = false;
static volatile int refusals = 0;

static void onEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) gotIp = true;
  if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) return;
  uint8_t reason = info.wifi_sta_disconnected.reason;
  if (reason == WIFI_REASON_ASSOC_LEAVE) return;           // our own doing
  if (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
      reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_MIC_FAILURE) refusals = refusals + 1;
  dropped = true;
}

// Leaves the current network, then joins `target` once that has settled.
static void joinSoon() {
  WiFi.disconnect();
  joinDue = true;
  joinAt = millis() + SETTLE_MS;
}

static void joinNow() {
  joinDue = false;
  gotIp = dropped = false;
  joinedAt = millis();
  if (target.ssid[0]) WiFi.begin(target.ssid, target.password[0] ? target.password : nullptr);
}

void netBegin() {
  WiFi.persistent(false);                      // settings.cpp keeps the login
  WiFi.onEvent(onEvent);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  target = wifiLogin();
  upAt = millis();
  joinNow();
}

bool netConnected() { return WiFi.status() == WL_CONNECTED; }
uint32_t netDownMs() { return netConnected() ? 0 : millis() - upAt; }

void netLoop() {
  uint32_t now = millis();
  if (netConnected()) upAt = now;
  if (joinDue && (int32_t)(now - joinAt) >= 0) joinNow();
  if (joinDue) return;

  if (mode == Mode::Normal) {
    // The library retries by itself after most failures, but not all.
    if (target.ssid[0] && !netConnected() && now - joinedAt > REJOIN_MS) joinSoon();
  } else if (mode == Mode::Trying) {
    if (gotIp) {
      result = TryState::Joined;
      mode = Mode::Normal;
      WiFi.setAutoReconnect(true);
    } else if (refusals >= 2 || now - startedAt > TRY_MS) {
      result = refusals ? TryState::WrongPassword : TryState::NoAnswer;
      mode = Mode::Paused;
      WiFi.disconnect();
    } else if (dropped) {
      dropped = false;
      joinSoon();
    }
  }
}

void netScan() {
  WiFi.setAutoReconnect(false);
  if (!netConnected()) WiFi.disconnect();      // it cannot look around while joining
  joinDue = false;
  mode = Mode::Scanning;
  startedAt = millis();
  scanTriedAt = startedAt - 100;
  WiFi.scanDelete();
}

bool netScanDone(std::vector<Network>& out) {
  if (mode != Mode::Scanning) return false;
  int n = WiFi.scanComplete();
  uint32_t now = millis();
  if (n < 0 && now - startedAt < SCAN_MS) {
    if (n == WIFI_SCAN_FAILED && now - scanTriedAt > 400) {   // not started, or refused while still leaving
      scanTriedAt = now;
      WiFi.scanNetworks(true);
    }
    return false;
  }
  out.clear();
  for (int i = 0; i < n; i++) {
    Network w;
    strlcpy(w.ssid, WiFi.SSID(i).c_str(), sizeof w.ssid);
    w.rssi = WiFi.RSSI(i);
    w.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    if (w.ssid[0]) out.push_back(w);
  }
  WiFi.scanDelete();
  std::sort(out.begin(), out.end(), [](const Network& a, const Network& b) { return a.rssi > b.rssi; });
  // One network often has several access points: keep the strongest.
  std::vector<Network> unique;
  for (const Network& w : out)
    if (std::none_of(unique.begin(), unique.end(), [&](const Network& u) { return !strcmp(u.ssid, w.ssid); }))
      unique.push_back(w);
  out.swap(unique);
  mode = Mode::Paused;
  return true;
}

void netTry(const WifiLogin& login) {
  target = login;
  mode = Mode::Trying;
  result = TryState::Trying;
  refusals = 0;
  startedAt = millis();
  WiFi.setAutoReconnect(false);
  joinSoon();
}

TryState netTryState() { return result; }

void netResume() {
  if (mode == Mode::Normal) return;
  mode = Mode::Normal;
  result = TryState::Idle;
  WiFi.setAutoReconnect(true);
  target = wifiLogin();
  if (!target.ssid[0]) WiFi.disconnect();
  else if (!netConnected() || strcmp(WiFi.SSID().c_str(), target.ssid)) joinSoon();
}
