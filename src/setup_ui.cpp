#include "setup_ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"
#include "settings.h"
#include "theme.h"

struct City { const char* name; float lat, lon; };
static const City CITIES[] = {
  { "Amsterdam", 52.3676f, 4.9041f },      { "Athens", 37.9838f, 23.7275f },
  { "Atlanta", 33.7490f, -84.3880f },      { "Auckland", -36.8509f, 174.7645f },
  { "Bangkok", 13.7563f, 100.5018f },      { "Barcelona", 41.3874f, 2.1686f },
  { "Beijing", 39.9042f, 116.4074f },      { "Belfast", 54.5973f, -5.9301f },
  { "Berlin", 52.5200f, 13.4050f },        { "Birmingham", 52.4862f, -1.8904f },
  { "Bristol", 51.4545f, -2.5879f },       { "Brussels", 50.8503f, 4.3517f },
  { "Buenos Aires", -34.6037f, -58.3816f }, { "Cairo", 30.0444f, 31.2357f },
  { "Cape Town", -33.9249f, 18.4241f },    { "Cardiff", 51.4816f, -3.1791f },
  { "Chicago", 41.8781f, -87.6298f },      { "Copenhagen", 55.6761f, 12.5683f },
  { "Dallas", 32.7767f, -96.7970f },       { "Delhi", 28.6139f, 77.2090f },
  { "Denver", 39.7392f, -104.9903f },      { "Doha", 25.2854f, 51.5310f },
  { "Dubai", 25.2048f, 55.2708f },         { "Dublin", 53.3498f, -6.2603f },
  { "Edinburgh", 55.9533f, -3.1883f },     { "Frankfurt", 50.1109f, 8.6821f },
  { "Geneva", 46.2044f, 6.1432f },         { "Glasgow", 55.8642f, -4.2518f },
  { "Helsinki", 60.1699f, 24.9384f },      { "Hong Kong", 22.3193f, 114.1694f },
  { "Istanbul", 41.0082f, 28.9784f },      { "Jakarta", -6.2088f, 106.8456f },
  { "Johannesburg", -26.2041f, 28.0473f }, { "Lagos", 6.5244f, 3.3792f },
  { "Leeds", 53.8008f, -1.5491f },         { "Lisbon", 38.7223f, -9.1393f },
  { "Liverpool", 53.4084f, -2.9916f },     { "London", 51.5074f, -0.1278f },
  { "Los Angeles", 34.0522f, -118.2437f }, { "Madrid", 40.4168f, -3.7038f },
  { "Manchester", 53.4808f, -2.2426f },    { "Melbourne", -37.8136f, 144.9631f },
  { "Mexico City", 19.4326f, -99.1332f },  { "Miami", 25.7617f, -80.1918f },
  { "Milan", 45.4642f, 9.1900f },          { "Montreal", 45.5019f, -73.5674f },
  { "Mumbai", 19.0760f, 72.8777f },        { "Munich", 48.1351f, 11.5820f },
  { "Nairobi", -1.2921f, 36.8219f },       { "New York", 40.7128f, -74.0060f },
  { "Newcastle", 54.9783f, -1.6178f },     { "Oslo", 59.9139f, 10.7522f },
  { "Paris", 48.8566f, 2.3522f },          { "Perth", -31.9523f, 115.8613f },
  { "Prague", 50.0755f, 14.4378f },        { "Rome", 41.9028f, 12.4964f },
  { "San Francisco", 37.7749f, -122.4194f }, { "Sao Paulo", -23.5558f, -46.6396f },
  { "Seattle", 47.6062f, -122.3321f },     { "Seoul", 37.5665f, 126.9780f },
  { "Singapore", 1.3521f, 103.8198f },     { "Stockholm", 59.3293f, 18.0686f },
  { "Sydney", -33.8688f, 151.2093f },      { "Tokyo", 35.6762f, 139.6503f },
  { "Toronto", 43.6532f, -79.3832f },      { "Vancouver", 49.2827f, -123.1207f },
  { "Vienna", 48.2082f, 16.3738f },        { "Warsaw", 52.2297f, 21.0122f },
  { "Washington DC", 38.9072f, -77.0369f }, { "Zurich", 47.3769f, 8.5417f },
};
static constexpr int CITY_COUNT = sizeof CITIES / sizeof CITIES[0];
static constexpr int CITY_ROWS = 7, CITIES_A_PAGE = 2 * CITY_ROWS, NETWORKS_A_PAGE = 6;

// What a tap can land on. Printable characters stand for themselves.
enum Id : int {
  Delete = 200, Shift, Symbols, Done, Back, Close, OpenWifi, OpenCities, Previous, Next,
  ScanAgain, OtherNetwork, TypeCoords, TryAgain, FirstItem = 1000
};
struct Target { Box box; int id; };
static std::vector<Target> targets;            // of the page last drawn

static SetupPage page = SetupPage::Closed;
static int sheet = 0;                          // page number within a list
static bool scanning = false, shifted = false, symbols = false;
static std::vector<Network> networks;
static WifiLogin login;                        // being entered
static bool loginOpen = false, hiddenNetwork = false;
static TryState outcome = TryState::Idle;
static char latText[12] = "", lonText[12] = "";
static const char* problem = nullptr;          // shown under the text box

static void show(SetupPage p) {
  page = p;
  targets.clear();                             // nothing to hit until it is drawn
  sheet = 0;
  shifted = symbols = false;
  problem = nullptr;
}

static void showNetworks() {
  show(SetupPage::Networks);
  networks.clear();
  scanning = true;
  netScan();
}

static void join() {
  show(SetupPage::Joining);
  outcome = TryState::Trying;
  netTry(login);
}

void setupOpen(SetupPage p) {
  if (p == SetupPage::Networks) showNetworks();
  else show(p);
}

SetupPage setupPage() { return page; }

void setupLoop() {
  if (page == SetupPage::Networks && scanning && netScanDone(networks)) scanning = false;
  if (page == SetupPage::Joining && outcome == TryState::Trying) {
    outcome = netTryState();
    if (outcome == TryState::Joined) {
      saveWifiLogin(login);
      show(homeNow().set ? SetupPage::Closed : SetupPage::Cities);
    }
  }
}

// ----------------------------------------------------------------- input

static bool parseCoord(const char* s, float limit, float& out) {
  char* end;
  out = strtof(s, &end);
  return end != s && !*end && fabsf(out) <= limit;
}

static void goBack() {
  switch (page) {
    case SetupPage::Networks:
      netResume();
      show(SetupPage::Menu);
      break;
    case SetupPage::NetworkName:
    case SetupPage::Joining:   showNetworks(); break;
    case SetupPage::Password:
      if (hiddenNetwork) show(SetupPage::NetworkName);
      else showNetworks();
      break;
    case SetupPage::Latitude:  show(SetupPage::Cities); break;
    case SetupPage::Longitude: show(SetupPage::Latitude); break;
    default:                   show(SetupPage::Menu); break;
  }
}

// The text box of the current page, or null if it has none.
static char* textBox(size_t& size) {
  switch (page) {
    case SetupPage::NetworkName: size = sizeof login.ssid; return login.ssid;
    case SetupPage::Password:    size = 64; return login.password;      // 63 is the longest allowed
    case SetupPage::Latitude:    size = sizeof latText; return latText;
    case SetupPage::Longitude:   size = sizeof lonText; return lonText;
    default: return nullptr;
  }
}

static void typed(int c) {
  size_t size, len;
  char* text = textBox(size);
  if (!text) return;
  len = strlen(text);
  problem = nullptr;
  if (c == Delete) {
    if (len) text[len - 1] = 0;
    return;
  }
  if (page == SetupPage::Latitude || page == SetupPage::Longitude) {
    if ((c == '-' && len) || (c == '.' && strchr(text, '.'))) return;
  }
  if (len + 1 >= size) return;
  text[len] = c;
  text[len + 1] = 0;
  shifted = false;
}

static void done() {
  float lat, lon;
  size_t len = strlen(login.password);
  switch (page) {
    case SetupPage::NetworkName:
      if (!login.ssid[0]) problem = "Type the network's name";
      else show(SetupPage::Password);
      break;
    case SetupPage::Password:
      if (len < 8 && !(hiddenNetwork && !len)) problem = "Passwords have at least 8 characters";
      else join();
      break;
    case SetupPage::Latitude:
      if (parseCoord(latText, 89.9f, lat)) show(SetupPage::Longitude);
      else problem = "Latitude is between -90 and 90";
      break;
    case SetupPage::Longitude:
      if (!parseCoord(lonText, 180, lon)) problem = "Longitude is between -180 and 180";
      else {
        parseCoord(latText, 89.9f, lat);
        saveHome(lat, lon, "");
        show(SetupPage::Closed);
      }
      break;
    default: break;
  }
}

static int sheetCount() {
  int items = page == SetupPage::Cities ? CITY_COUNT : (int)networks.size();
  int each = page == SetupPage::Cities ? CITIES_A_PAGE : NETWORKS_A_PAGE;
  return items ? (items + each - 1) / each : 1;
}

static void turn(int by) {
  if (page != SetupPage::Cities && page != SetupPage::Networks) return;
  int to = sheet + by;
  if (to < 0 || to >= sheetCount()) return;
  sheet = to;
  targets.clear();
}

static void picked(int item) {
  if (page == SetupPage::Cities && item < CITY_COUNT) {
    saveHome(CITIES[item].lat, CITIES[item].lon, CITIES[item].name);
    show(SetupPage::Closed);
  } else if (page == SetupPage::Networks && item < (int)networks.size()) {
    login = WifiLogin();
    strcpy(login.ssid, networks[item].ssid);
    loginOpen = networks[item].open;
    hiddenNetwork = false;
    if (loginOpen) join();
    else show(SetupPage::Password);
  }
}

void setupTap(int x, int y) {
  int id = 0;
  for (const Target& t : targets)
    if (x >= t.box.x && x < t.box.x + t.box.w && y >= t.box.y && y < t.box.y + t.box.h) id = t.id;
  switch (id) {
    case 0: break;
    case Shift:        shifted = !shifted; break;
    case Symbols:      symbols = !symbols; targets.clear(); break;
    case Done:         done(); break;
    case Back:         goBack(); break;
    case Close:        show(SetupPage::Closed); break;
    case OpenWifi:     showNetworks(); break;
    case OpenCities:   show(SetupPage::Cities); break;
    case Previous:     turn(-1); break;
    case Next:         turn(1); break;
    case ScanAgain:    showNetworks(); break;
    case OtherNetwork:
      login = WifiLogin();
      loginOpen = false;
      hiddenNetwork = true;
      show(SetupPage::NetworkName);
      break;
    case TypeCoords:
      latText[0] = lonText[0] = 0;
      show(SetupPage::Latitude);
      break;
    case TryAgain:
      if (loginOpen || outcome == TryState::NoAnswer) join();
      else show(SetupPage::Password);
      break;
    default:
      if (id >= FirstItem) picked(id - FirstItem);
      else typed(id);
  }
}

void setupSwipe(bool left) {
  if (page == SetupPage::Menu && left) show(SetupPage::Closed);
  else turn(left ? 1 : -1);
}

// --------------------------------------------------------------- drawing

// The display fonts have only plain characters.
static void plain(char (&dst)[33], const char* src) {
  int n = 0;
  for (; *src && n < 32; src++) {
    if (((uint8_t)*src & 0xC0) == 0x80) continue;         // rest of a longer character
    dst[n++] = *src >= 32 && *src < 127 ? *src : '?';
  }
  dst[n] = 0;
}

static void button(LGFX_Sprite& g, Box b, int id, const char* label, bool enabled = true) {
  g.fillRoundRect(b.x, b.y, b.w, b.h, 8, PANEL);
  g.drawRoundRect(b.x, b.y, b.w, b.h, 8, enabled ? RING_TEXT : RING);
  g.setTextDatum(textdatum_t::middle_center);
  g.setTextColor(enabled ? TEXT : RING);
  g.drawString(label, b.x + b.w / 2, b.y + b.h / 2 + 1);
  if (enabled) targets.push_back({ b, id });
}

static void heading(LGFX_Sprite& g, const char* title, bool back = true) {
  g.setFont(&fonts::DejaVu18);
  if (back) button(g, { 8, 8, 84, 42 }, Back, "Back");
  g.setTextDatum(textdatum_t::middle_center);
  g.setTextColor(TEXT);
  g.drawString(title, 240, 30);
}

// Keys fill the space without gaps, so a touch between two still counts.
static void key(LGFX_Sprite& g, int x, int y, int w, int h, int id, const char* label, uint32_t colour) {
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 6, PANEL);
  g.drawRoundRect(x + 2, y + 2, w - 4, h - 4, 6, RING);
  g.setTextDatum(textdatum_t::middle_center);
  g.setTextColor(colour);
  g.drawString(label, x + w / 2, y + h / 2 + 1);
  targets.push_back({ { x, y, w, h }, id });
}

static void keyRow(LGFX_Sprite& g, const char* chars, int x, int y) {
  char label[2] = "";
  for (; *chars; chars++, x += 48) {
    label[0] = shifted && *chars >= 'a' && *chars <= 'z' ? *chars - 32 : *chars;
    key(g, x, y, 48, 54, label[0], label, TEXT);
  }
}

static void keyboard(LGFX_Sprite& g, const char* doneLabel) {
  constexpr int TOP = 206, H = 54;
  g.setFont(&fonts::DejaVu24);
  if (symbols) {
    keyRow(g, "!\"#$%&'()*", 0, TOP);
    keyRow(g, "+,-./:;<=>", 0, TOP + H);
    keyRow(g, "?@[\\]^_`{|", 0, TOP + 2 * H);
    keyRow(g, "}~", 192, TOP + 3 * H);
  } else {
    keyRow(g, "1234567890", 0, TOP);
    keyRow(g, "qwertyuiop", 0, TOP + H);
    keyRow(g, "asdfghjkl", 24, TOP + 2 * H);
    keyRow(g, "zxcvbnm", 72, TOP + 3 * H);
  }
  g.setFont(&fonts::DejaVu18);
  if (!symbols) key(g, 0, TOP + 3 * H, 72, H, Shift, "Shift", shifted ? ARM : DIM);
  key(g, 408, TOP + 3 * H, 72, H, Delete, "Del", DIM);
  key(g, 0, TOP + 4 * H, 100, H, Symbols, symbols ? "abc" : "#+=", DIM);
  key(g, 100, TOP + 4 * H, 260, H, ' ', "space", DIM);
  key(g, 360, TOP + 4 * H, 120, H, Done, doneLabel, ARM);
}

static void keypad(LGFX_Sprite& g, const char* doneLabel) {
  constexpr int TOP = 206, W = 112, H = 67;
  static const char KEYS[] = "123456789-0.";
  g.setFont(&fonts::DejaVu24);
  for (int i = 0; i < 12; i++) {
    char label[2] = { KEYS[i], 0 };
    key(g, 4 + i % 3 * W, TOP + i / 3 * H, W, H, KEYS[i], label, TEXT);
  }
  g.setFont(&fonts::DejaVu18);
  key(g, 4 + 3 * W, TOP, 136, 2 * H, Delete, "Del", DIM);
  key(g, 4 + 3 * W, TOP + 2 * H, 136, 2 * H, Done, doneLabel, ARM);
}

// The box being typed in, with a prompt above and a hint or problem below.
static void entry(LGFX_Sprite& g, const char* prompt, const char* text, const char* hint) {
  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu18);
  g.setTextColor(DIM);
  drawFitted(g, prompt, 16, 66, 448);
  g.fillRoundRect(14, 96, 452, 52, 8, PANEL);
  g.drawRoundRect(14, 96, 452, 52, 8, RING_TEXT);
  g.setFont(&fonts::DejaVu24);
  while (g.textWidth(text) > 420) text++;                 // keep the end in view
  g.setTextColor(TEXT);
  g.drawString(text, 24, 110);
  g.fillRect(27 + g.textWidth(text), 106, 2, 32, ARM);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(problem ? RED : DIM);
  g.drawString(problem ? problem : hint, 16, 160);
}

static void listFooter(LGFX_Sprite& g) {
  g.setFont(&fonts::DejaVu24);
  button(g, { 8, 414, 66, 58 }, Previous, "<", sheet > 0);
  button(g, { 406, 414, 66, 58 }, Next, ">", sheet < sheetCount() - 1);
  if (sheetCount() > 1) {
    char buf[24];
    snprintf(buf, sizeof buf, "%d of %d", sheet + 1, sheetCount());
    g.setFont(&fonts::DejaVu12);
    g.setTextDatum(textdatum_t::middle_right);
    g.setTextColor(DIM);
    g.drawString(buf, 470, 30);
  }
  g.setFont(&fonts::DejaVu18);
}

static void placeText(char* buf, size_t n, float lat, float lon) {
  snprintf(buf, n, "%.4f %c, %.4f %c", fabsf(lat), lat < 0 ? 'S' : 'N', fabsf(lon), lon < 0 ? 'W' : 'E');
}

static void menuItem(LGFX_Sprite& g, int y, int id, const char* label, const char* value, const char* detail) {
  g.fillRoundRect(14, y, 452, 120, 10, PANEL);
  g.drawRoundRect(14, y, 452, 120, 10, RING_TEXT);
  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(DIM);
  g.drawString(label, 30, y + 14);
  g.drawString(detail, 30, y + 88);
  g.setFont(&fonts::DejaVu24);
  g.setTextColor(TEXT);
  drawFitted(g, value, 30, y + 44, 330);
  g.setFont(&fonts::DejaVu18);
  g.setTextDatum(textdatum_t::middle_right);
  g.setTextColor(ARM);
  g.drawString("Change", 452, y + 60);
  targets.push_back({ { 14, y, 452, 120 }, id });
}

static void drawMenu(LGFX_Sprite& g) {
  heading(g, "Settings", false);
  char ssid[33], coords[40];
  plain(ssid, wifiLogin().ssid);
  menuItem(g, 70, OpenWifi, "Wi-Fi", ssid[0] ? ssid : "Not set",
           netConnected() ? "Connected" : ssid[0] ? "Not connected" : "Tap to choose a network");
  Home h = homeNow();
  placeText(coords, sizeof coords, h.lat, h.lon);
  menuItem(g, 210, OpenCities, "Location", !h.set ? "Not set" : h.name[0] ? h.name : coords,
           !h.set ? "Tap to choose a place" : h.name[0] ? coords : "Your own coordinates");
  g.setFont(&fonts::DejaVu18);
  button(g, { 14, 414, 452, 52 }, Close, "Back to radar");
}

static void drawNetworks(LGFX_Sprite& g) {
  heading(g, "Choose Wi-Fi");
  listFooter(g);
  button(g, { 82, 414, 154, 58 }, ScanAgain, "Scan again", !scanning);
  button(g, { 244, 414, 154, 58 }, OtherNetwork, "Other...");
  if (scanning || networks.empty()) {
    g.setTextDatum(textdatum_t::middle_center);
    g.setTextColor(TEXT);
    g.drawString(scanning ? "Looking for networks..." : "No 2.4 GHz networks found", 240, 220);
    return;
  }
  char current[33] = "";
  if (netConnected()) strcpy(current, wifiLogin().ssid);
  for (int i = 0; i < NETWORKS_A_PAGE; i++) {
    int n = sheet * NETWORKS_A_PAGE + i, y = 60 + i * 58;
    if (n >= (int)networks.size()) break;
    const Network& w = networks[n];
    char name[33];
    plain(name, w.ssid);
    g.fillRoundRect(8, y, 464, 52, 8, PANEL);
    g.setTextDatum(textdatum_t::middle_left);
    g.setFont(&fonts::DejaVu18);
    bool here = !strcmp(w.ssid, current);
    g.setTextColor(here ? ARM : TEXT);
    drawFitted(g, name, 22, y + 27, 300);
    g.setFont(&fonts::DejaVu12);
    g.setTextDatum(textdatum_t::middle_right);
    g.setTextColor(DIM);
    if (here || w.open) g.drawString(here ? "Connected" : "Open", 418, y + 27);
    int bars = w.rssi > -55 ? 4 : w.rssi > -67 ? 3 : w.rssi > -78 ? 2 : 1;
    for (int b = 0; b < 4; b++) g.fillRect(430 + b * 8, y + 32 - b * 5, 5, 6 + b * 5, b < bars ? ARM : RING);
    targets.push_back({ { 8, y, 464, 58 }, FirstItem + n });
  }
}

static void drawJoining(LGFX_Sprite& g) {
  char name[33];
  plain(name, login.ssid);
  heading(g, "Wi-Fi");
  g.setTextDatum(textdatum_t::middle_center);
  g.setFont(&fonts::DejaVu24);
  g.setTextColor(TEXT);
  drawFitted(g, name, 240, 170, 440);
  g.setFont(&fonts::DejaVu18);
  bool trying = outcome == TryState::Trying, refused = outcome == TryState::WrongPassword;
  g.setTextColor(trying ? DIM : RED);
  g.drawString(trying ? "Connecting..." : refused && !loginOpen ? "Could not join: check the password"
                                                              : "No answer from this network", 240, 215);
  if (!trying) button(g, { 100, 270, 280, 58 }, TryAgain, refused && !loginOpen ? "Change password" : "Try again");
}

static void drawCities(LGFX_Sprite& g) {
  heading(g, "Choose location");
  listFooter(g);
  button(g, { 82, 414, 316, 58 }, TypeCoords, "Enter coordinates");
  Home h = homeNow();
  for (int i = 0; i < CITIES_A_PAGE; i++) {
    int n = sheet * CITIES_A_PAGE + i;
    if (n >= CITY_COUNT) break;
    int x = i < CITY_ROWS ? 8 : 244, y = 58 + i % CITY_ROWS * 50;
    g.fillRoundRect(x, y, 228, 45, 8, PANEL);
    g.setTextDatum(textdatum_t::middle_left);
    g.setTextColor(!strcmp(CITIES[n].name, h.name) ? ARM : TEXT);
    g.drawString(CITIES[n].name, x + 14, y + 23);
    targets.push_back({ { x, y, 228, 50 }, FirstItem + n });
  }
}

static void drawCoord(LGFX_Sprite& g, bool latitude) {
  const char* text = latitude ? latText : lonText;
  char hint[72];
  float v;
  // Spelling out the direction shows up a forgotten minus sign.
  if (parseCoord(text, latitude ? 89.9f : 180, v))
    snprintf(hint, sizeof hint, "%.5f degrees %s", fabsf(v),
             latitude ? (v < 0 ? "south" : "north") : (v < 0 ? "west" : "east"));
  else strcpy(hint, latitude ? "Start with - if you are south of the equator. Example: 51.5074"
                             : "Start with - if you are west of Greenwich. Example: -0.1278");
  heading(g, "Coordinates");
  entry(g, latitude ? "Latitude, in decimal degrees" : "Longitude, in decimal degrees", text, hint);
  keypad(g, latitude ? "Next" : "Save");
}

void drawSetup(LGFX_Sprite& g) {
  targets.clear();
  g.fillScreen(BG);
  char prompt[64], name[33];
  switch (page) {
    case SetupPage::Menu:     drawMenu(g); break;
    case SetupPage::Networks: drawNetworks(g); break;
    case SetupPage::NetworkName:
      heading(g, "Other network");
      entry(g, "Network name", login.ssid, "Exactly as it is written, including capitals");
      keyboard(g, "Next");
      break;
    case SetupPage::Password:
      plain(name, login.ssid);
      snprintf(prompt, sizeof prompt, "For %s", name);
      heading(g, "Wi-Fi password");
      entry(g, prompt, login.password, hiddenNetwork ? "Leave it empty if the network has no password" : "");
      keyboard(g, "Join");
      break;
    case SetupPage::Joining:   drawJoining(g); break;
    case SetupPage::Cities:    drawCities(g); break;
    case SetupPage::Latitude:  drawCoord(g, true); break;
    case SetupPage::Longitude: drawCoord(g, false); break;
    case SetupPage::Closed: break;
  }
}
