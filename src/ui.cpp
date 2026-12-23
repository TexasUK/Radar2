#include "ui.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "theme.h"

// Layout, for the 480 x 480 panel
static constexpr int CX = 240, CY = 236, RADIUS = 212, RINGS = 5;
static constexpr int BTN_R = 30, BTN_Y = 440, MINUS_X = 40, PLUS_X = 440;
static constexpr int PILL_X = 390, PILL_Y = 6, PILL_W = 84, PILL_H = 34;
static constexpr int TOUCH_SLOP = 34;

static constexpr float RAD = 0.017453293f;

struct Blip { int x, y; float km; const Aircraft* a; };
struct Target { int x, y; char hex[8]; };
static std::vector<Target> targets;
static Box messageBox;               // empty unless there is a message to tap

static bool overlaps(const Box& a, const Box& b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// 12345 -> "12,345"
static void withCommas(char* out, size_t n, int32_t v) {
  int32_t a = v < 0 ? -v : v;
  const char* s = v < 0 ? "-" : "";
  if (a >= 1000) snprintf(out, n, "%s%d,%03d", s, (int)(a / 1000), (int)(a % 1000));
  else snprintf(out, n, "%s%d", s, (int)a);
}

static uint32_t heightColour(const Aircraft& a) {
  if (a.emergency()) return RED;
  int32_t h = a.bestHeightFt();
  if (a.onGround || h == NO_VALUE) return DIM;
  return h < 5000 ? LOW_AC : h < 20000 ? MID_AC : HIGH_AC;
}

static void pointAt(float deg, float r, int& x, int& y) {
  x = CX + lroundf(r * sinf(deg * RAD));
  y = CY - lroundf(r * cosf(deg * RAD));
}

static void drawSweep(LGFX_Sprite& g, float deg) {
  constexpr int STEPS = 40;
  constexpr float STEP_DEG = 1.6f;
  int x1, y1, x2, y2;
  for (int i = STEPS; i > 0; i--) {
    float k = 1.0f - (float)i / STEPS;
    uint32_t green = 100 * k * k;
    pointAt(deg - i * STEP_DEG, RADIUS, x1, y1);
    pointAt(deg - (i - 1) * STEP_DEG, RADIUS, x2, y2);
    g.fillTriangle(CX, CY, x1, y1, x2, y2, (green << 8) | (green / 3));
  }
}

static void drawPlane(LGFX_Sprite& g, int x, int y, float track, uint32_t colour) {
  if (track < 0) {
    g.fillCircle(x, y, 5, colour);
    return;
  }
  float s = sinf(track * RAD), c = cosf(track * RAD);
  auto px = [&](float f, float r) { return x + (int)lroundf(f * s + r * c); };
  auto py = [&](float f, float r) { return y - (int)lroundf(f * c - r * s); };
  g.fillTriangle(px(12, 0), py(12, 0), px(-8, 8), py(-8, 8), px(-4, 0), py(-4, 0), colour);
  g.fillTriangle(px(12, 0), py(12, 0), px(-8, -8), py(-8, -8), px(-4, 0), py(-4, 0), colour);
}

// Long thin wings, a slim body and a tailplane.
static void drawGlider(LGFX_Sprite& g, int x, int y, float track, uint32_t colour) {
  if (track < 0) track = 0;
  float s = sinf(track * RAD), c = cosf(track * RAD);
  auto line = [&](float f1, float r1, float f2, float r2) {
    g.drawWideLine(x + f1 * s + r1 * c, y - f1 * c + r1 * s, x + f2 * s + r2 * c, y - f2 * c + r2 * s, 1.1f, colour);
  };
  line(3, -13, 3, 13);
  line(8, 0, -9, 0);
  line(-9, -4, -9, 4);
}

// Airfields change only with the scale or location, so their layout is worked out once.
struct FieldLabel { int x, y; Box text; const Airfield* field; };
static std::vector<FieldLabel> fields;

static void layOutAirfields(LGFX_Sprite& g, const RadarInfo& info) {
  static float forKm = -1, forLat, forLon;
  if (forKm == info.rangeKm && forLat == info.homeLat && forLon == info.homeLon) return;
  forKm = info.rangeKm;
  forLat = info.homeLat;
  forLon = info.homeLon;
  fields.clear();
  std::vector<NearbyAirfield> found;
  airfieldsNear(info.airfields, info.airfieldCount, info.homeLat, info.homeLon, info.rangeKm, found);

  // Keep clear of the corners, the compass points and the ring distances
  std::vector<Box> taken = { { 0, 0, 112, 56 }, { 368, 0, 112, 62 }, { 0, BTN_Y - BTN_R - 4, 76, 80 },
                             { 404, BTN_Y - BTN_R - 4, 76, 80 }, { CX + RADIUS + 4, CY - 8, 24, 16 },
                             { 0, CY - 8, CX - RADIUS - 4, 16 } };
  for (int i = 1; i <= RINGS; i++) taken.push_back({ CX + 2, CY + RADIUS * i / RINGS - 16, 26, 15 });

  g.setFont(&fonts::DejaVu9);
  for (const NearbyAirfield& n : found) {
    FieldLabel f { 0, 0, {}, n.field };
    pointAt(n.bearing, n.km / info.rangeKm * RADIUS, f.x, f.y);
    int w = g.textWidth(n.field->name), h = 10;
    const Box spots[] = { { f.x + 6, f.y - 5, w, h }, { f.x - 6 - w, f.y - 5, w, h },
                          { f.x - w / 2, f.y + 6, w, h }, { f.x - w / 2, f.y - 16, w, h } };
    for (const Box& s : spots) {
      if (s.x < 0 || s.x + s.w > 480 || s.y < 24 || s.y + s.h > CY + RADIUS) continue;
      if (std::any_of(taken.begin(), taken.end(), [&](const Box& t) { return overlaps(t, s); })) continue;
      if (std::any_of(fields.begin(), fields.end(), [&](const FieldLabel& o) {
            return overlaps(o.text, s) || overlaps({ o.x - 4, o.y - 4, 8, 8 }, s) ||
                   overlaps(o.text, { f.x - 4, f.y - 4, 8, 8 }); })) continue;
      f.text = s;
      fields.push_back(f);
      break;
    }
  }
}

static void drawAirfields(LGFX_Sprite& g) {
  g.setFont(&fonts::DejaVu9);
  g.setTextDatum(textdatum_t::top_left);
  g.setTextColor(FIELD);
  for (const FieldLabel& f : fields) {
    g.drawCircle(f.x, f.y, 3, FIELD);
    g.drawString(f.field->name, f.text.x, f.text.y);
  }
}

static void drawButton(LGFX_Sprite& g, int x, bool plus, bool enabled) {
  uint32_t c = enabled ? TEXT : 0x3A4A40;
  g.fillCircle(x, BTN_Y, BTN_R, PANEL);
  g.drawCircle(x, BTN_Y, BTN_R, enabled ? RING_TEXT : RING);
  g.fillRect(x - 11, BTN_Y - 2, 23, 4, c);
  if (plus) g.fillRect(x - 2, BTN_Y - 11, 4, 23, c);
}

void drawRadar(LGFX_Sprite& g, const std::vector<Aircraft>& list, const RadarInfo& info, uint32_t nowMs) {
  char buf[48];
  g.fillScreen(BG);
  drawSweep(g, info.sweepDeg);

  // Rings, cross-hairs and the arm
  for (int i = 1; i <= RINGS; i++) g.drawCircle(CX, CY, RADIUS * i / RINGS, RING);
  g.drawCircle(CX, CY, RADIUS + 1, RING);
  g.drawFastHLine(CX - RADIUS, CY, 2 * RADIUS, RING);
  g.drawFastVLine(CX, CY - RADIUS, 2 * RADIUS, RING);
  int ax, ay;
  pointAt(info.sweepDeg, RADIUS, ax, ay);
  g.drawWideLine(CX, CY, ax, ay, 1.2f, ARM);
  g.fillCircle(CX, CY, 3, TEXT);

  // Ring distances and compass points
  g.setFont(&fonts::DejaVu12);
  g.setTextDatum(textdatum_t::bottom_left);
  g.setTextColor(RING_TEXT);
  for (int i = 1; i <= RINGS; i++) {
    snprintf(buf, sizeof buf, "%g", info.rangeKm * i / RINGS);
    g.drawString(buf, CX + 4, CY + RADIUS * i / RINGS - 2);
  }
  g.setTextDatum(textdatum_t::middle_center);
  g.setTextColor(TEXT);
  g.drawString("N", CX, CY - RADIUS - 11);
  g.drawString("S", CX, CY + RADIUS + 11);
  g.drawString("E", CX + RADIUS + 13, CY);
  g.drawString("W", CX - RADIUS - 13, CY);

  if (info.airfields) {
    layOutAirfields(g, info);
    drawAirfields(g);
    g.setFont(&fonts::DejaVu12);
  }

  // Aircraft in range, nearest first so they get first call on label space
  static std::vector<Blip> blips;
  blips.clear();
  targets.clear();
  for (const Aircraft& a : list) {
    if (a.onGround && !info.showGround) continue;
    float lat, lon;
    positionNow(a, nowMs, lat, lon);
    Polar p = polarFrom(info.homeLat, info.homeLon, lat, lon);
    if (p.km > info.rangeKm) continue;
    Blip b { 0, 0, p.km, &a };
    pointAt(p.bearing, p.km / info.rangeKm * RADIUS, b.x, b.y);
    blips.push_back(b);
  }
  std::sort(blips.begin(), blips.end(), [](const Blip& a, const Blip& b) { return a.km < b.km; });

  static std::vector<Box> used;
  used.clear();
  used.push_back({ 0, 0, 112, 56 });                       // range read-out
  used.push_back({ 368, 0, 112, 60 });                     // source switch and count
  used.push_back({ 0, BTN_Y - BTN_R - 4, 76, 80 });        // - button
  used.push_back({ 404, BTN_Y - BTN_R - 4, 76, 80 });      // + button
  used.push_back({ CX - 80, CY + RADIUS + 2, 160, 32 });   // S and the data line
  used.push_back({ CX - 8, 0, 16, 22 });                   // N
  used.push_back({ CX + RADIUS + 4, CY - 8, 24, 16 });     // E
  used.push_back({ 0, CY - 8, CX - RADIUS - 4, 16 });      // W
  for (const Blip& b : blips) used.push_back({ b.x - 9, b.y - 9, 18, 18 });

  g.setTextDatum(textdatum_t::top_left);
  for (const Blip& b : blips) {
    uint32_t colour = heightColour(*b.a);
    if (b.a->glider) drawGlider(g, b.x, b.y, b.a->track, colour);
    else drawPlane(g, b.x, b.y, b.a->track, colour);
    Target t { b.x, b.y, "" };
    strcpy(t.hex, b.a->hex);
    targets.push_back(t);

    if (b.a->onGround) strcpy(buf, "ground");
    else if (b.a->bestHeightFt() == NO_VALUE) buf[0] = 0;
    else { withCommas(buf, sizeof buf, b.a->bestHeightFt()); strcat(buf, " ft"); }

    int w = std::max(g.textWidth(b.a->name()), g.textWidth(buf)), h = buf[0] ? 27 : 13;
    const Box spots[] = { { b.x + 13, b.y - h / 2, w, h }, { b.x - 13 - w, b.y - h / 2, w, h },
                          { b.x - w / 2, b.y + 13, w, h }, { b.x - w / 2, b.y - 13 - h, w, h } };
    // First try to keep clear of airfield names too, then settle for less.
    for (int i = 0; i < 8; i++) {
      const Box& s = spots[i % 4];
      if (s.x < 0 || s.y < 0 || s.x + s.w > 480 || s.y + s.h > 480) continue;
      if (std::any_of(used.begin(), used.end(), [&](const Box& u) { return overlaps(u, s); })) continue;
      if (i < 4 && info.airfields && std::any_of(fields.begin(), fields.end(), [&](const FieldLabel& f) {
            return overlaps(f.text, s); })) continue;
      g.setTextColor(TEXT);
      g.drawString(b.a->name(), s.x, s.y);
      g.setTextColor(colour);
      if (buf[0]) g.drawString(buf, s.x, s.y + 14);
      used.push_back(s);
      break;
    }
  }

  // Corners
  g.setTextColor(TEXT);
  g.setFont(&fonts::DejaVu24);
  snprintf(buf, sizeof buf, "%g km", info.rangeKm);
  g.drawString(buf, 8, 8);
  g.fillRoundRect(PILL_X, PILL_Y, PILL_W, PILL_H, 17, PANEL);
  g.drawRoundRect(PILL_X, PILL_Y, PILL_W, PILL_H, 17, RING_TEXT);
  g.setFont(&fonts::DejaVu18);
  g.setTextDatum(textdatum_t::middle_center);
  g.drawString(info.mode == Source::Adsb ? "ADS-B" : info.mode == Source::Flarm ? "FLARM" : "Both",
               PILL_X + PILL_W / 2, PILL_Y + PILL_H / 2 + 1);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(DIM);
  g.setTextDatum(textdatum_t::top_right);
  snprintf(buf, sizeof buf, "%d aircraft", (int)blips.size());
  g.drawString(buf, 474, 45);
  g.setTextDatum(textdatum_t::top_left);
  g.drawString("range", 8, 36);
  g.setTextDatum(textdatum_t::bottom_center);
  if (info.dataAgeS > 30) {
    g.setTextColor(RED);
    snprintf(buf, sizeof buf, "No update for %d s", (int)info.dataAgeS);
  } else {
    snprintf(buf, sizeof buf, "Data: %s", info.source);
  }
  g.drawString(buf, CX, 479);
  drawButton(g, MINUS_X, false, info.canZoomOut);
  drawButton(g, PLUS_X, true, info.canZoomIn);

  messageBox = Box();
  if (info.message) {
    g.setFont(&fonts::DejaVu18);
    int w = g.textWidth(info.message) + 36;
    g.fillRoundRect(CX - w / 2, 300, w, 44, 8, PANEL);
    g.drawRoundRect(CX - w / 2, 300, w, 44, 8, RING_TEXT);
    g.setTextDatum(textdatum_t::middle_center);
    g.setTextColor(TEXT);
    g.drawString(info.message, CX, 322);
    if (info.messageTap) messageBox = { CX - w / 2 - 10, 290, w + 20, 64 };
  }
}

Hit radarHit(int x, int y, char (&hex)[8]) {
  auto dist2 = [&](int px, int py) { return (x - px) * (x - px) + (y - py) * (y - py); };
  const Box& m = messageBox;
  if (x >= m.x && x < m.x + m.w && y >= m.y && y < m.y + m.h) return Hit::Message;
  constexpr int BTN2 = (BTN_R + 12) * (BTN_R + 12);
  if (dist2(MINUS_X, BTN_Y) <= BTN2) return Hit::ZoomOut;
  if (dist2(PLUS_X, BTN_Y) <= BTN2) return Hit::ZoomIn;
  if (x >= PILL_X - 14 && y <= PILL_Y + PILL_H + 14) return Hit::SwitchSource;

  int best = TOUCH_SLOP * TOUCH_SLOP + 1;
  for (const Target& t : targets) {
    int d = dist2(t.x, t.y);
    if (d < best) { best = d; strcpy(hex, t.hex); }
  }
  return best <= TOUCH_SLOP * TOUCH_SLOP ? Hit::Plane : Hit::Nothing;
}

// ---------------------------------------------------------------- details

void drawFitted(LGFX_Sprite& g, const char* s, int x, int y, int maxW) {
  char buf[96];
  snprintf(buf, sizeof buf, "%s", s);
  size_t n = strlen(buf);
  while (n > 2 && g.textWidth(buf) > maxW) {
    n--;
    strcpy(buf + n - 2, "..");
  }
  g.drawString(buf, x, y);
}

static void bigTile(LGFX_Sprite& g, int x, const char* label, const char* value, const char* unit, uint32_t colour) {
  g.fillRoundRect(x, 118, 220, 90, 10, PANEL);
  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu18);
  g.setTextColor(DIM);
  g.drawString(label, x + 14, 125);
  g.setFont(&fonts::DejaVu40);
  g.setTextColor(colour);
  g.setTextDatum(textdatum_t::baseline_left);
  int w = g.drawString(value, x + 14, 192);
  g.setFont(&fonts::DejaVu18);
  g.drawString(unit, x + 20 + w, 192);
}

// A small label with its value underneath.
static void fieldAt(LGFX_Sprite& g, int x, int y, const char* label, const char* value, int maxW, bool degrees = false) {
  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(DIM);
  g.drawString(label, x, y);
  g.setFont(&fonts::DejaVu18);
  g.setTextColor(TEXT);
  drawFitted(g, value, x, y + 14, maxW);
  if (degrees) g.drawCircle(x + g.textWidth(value) + 4, y + 18, 2, TEXT);   // no degree sign in the font
}

// Row 0 runs the full width; rows 1 to 4 have two columns.
static void field(LGFX_Sprite& g, int col, int row, const char* label, const char* value, bool degrees = false) {
  fieldAt(g, col ? 256 : 24, 217 + row * 41, label, value, row ? 210 : 436, degrees);
}

static void feet(char* buf, size_t n, int32_t v) {
  if (v == NO_VALUE) { strcpy(buf, "--"); return; }
  withCommas(buf, n, v);
  strcat(buf, " ft");
}

void drawDetails(LGFX_Sprite& g, const Aircraft& a, const Route& route, float homeLat, float homeLon,
                 int32_t lostForS, uint32_t nowMs) {
  char buf[96];
  float lat, lon;
  positionNow(a, nowMs, lat, lon);
  bool found = !a.fromOgn && route.state == Route::Found;
  g.fillScreen(BG);

  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu40);
  g.setTextColor(a.emergency() ? RED : TEXT);
  drawFitted(g, a.name(), 20, 10, lostForS > 0 || a.emergency() ? 290 : 440);
  g.setFont(&fonts::DejaVu18);
  g.setTextColor(ARM);
  drawFitted(g, a.desc[0] ? a.desc : a.type[0] ? a.type : "Type not known", 22, 58, 436);
  g.setTextColor(DIM);
  const char* line3 = a.fromOgn ? "Seen by the Open Glider Network" : found && route.airline[0] ? route.airline : a.owner;
  if (line3[0]) drawFitted(g, line3, 22, 86, 436);

  if (lostForS > 0 || a.emergency()) {
    g.setFont(&fonts::DejaVu12);
    g.setTextDatum(textdatum_t::top_right);
    g.setTextColor(RED);
    if (lostForS > 0) snprintf(buf, sizeof buf, "Signal lost %d s ago", (int)lostForS);
    else snprintf(buf, sizeof buf, "EMERGENCY %s", a.squawk);
    g.drawString(buf, 460, 22);
  }

  int32_t height = a.bestHeightFt();
  if (a.onGround) bigTile(g, 14, "Height", "Ground", "", DIM);
  else {
    if (height != NO_VALUE) withCommas(buf, sizeof buf, height);
    bigTile(g, 14, a.heightFt == NO_VALUE && height != NO_VALUE ? "GPS height" : "Height",
            height != NO_VALUE ? buf : "--", "ft", heightColour(a));
  }
  snprintf(buf, sizeof buf, "%d", (int)a.speedKt);
  bigTile(g, 246, "Ground speed", a.speedKt != NO_VALUE ? buf : "--", "kt", TEXT);

  if (a.fromOgn) {
    field(g, 0, 0, "Competition number", a.compNo[0] ? a.compNo : "--");
  } else {
    bool doubtful = found && !route.plausibleAt(lat, lon);
    if (found) snprintf(buf, sizeof buf, "%s, from %s", route.to, route.from);
    else strcpy(buf, route.state == Route::Looking ? "Looking up..."
                     : route.state == Route::Failed ? "Look-up failed, will retry" : "Not known");
    field(g, 0, 0, doubtful ? "Destination - does not fit its position, may be wrong" : "Destination", buf);
  }

  Polar p = polarFrom(homeLat, homeLon, lat, lon);
  snprintf(buf, sizeof buf, "%.1f km", p.km);
  field(g, 0, 1, "Distance from you", buf);
  static const char* const POINTS[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  snprintf(buf, sizeof buf, "%s  %03d", POINTS[(int)((p.bearing + 22.5f) / 45) % 8], (int)lroundf(p.bearing) % 360);
  field(g, 1, 1, "Look towards", buf, true);

  if (a.climbFpm == NO_VALUE) strcpy(buf, "--");
  else if (abs(a.climbFpm) < (a.glider ? 20 : 100)) strcpy(buf, "Level");
  else if (a.glider) snprintf(buf, sizeof buf, "%s %.1f kt", a.climbFpm > 0 ? "Up" : "Down", abs(a.climbFpm) / 101.27f);
  else {
    char n[16];
    withCommas(n, sizeof n, abs(a.climbFpm));
    snprintf(buf, sizeof buf, "%s %s ft/min", a.climbFpm > 0 ? "Up" : "Down", n);
  }
  field(g, 0, 2, "Climb or descent", buf);
  if (a.track < 0) strcpy(buf, "--");
  else snprintf(buf, sizeof buf, "%03d", (int)lroundf(a.track) % 360);
  field(g, 1, 2, "Track", buf, a.track >= 0);

  field(g, 0, 3, "Registration", a.reg[0] ? a.reg : a.fromOgn ? "Not published" : "--");
  if (a.fromOgn) {
    feet(buf, sizeof buf, a.gpsHeightFt);
    field(g, 1, 3, "GPS height", buf);
  } else {
    field(g, 1, 3, "Type code", a.type[0] ? a.type : "--");
    field(g, 0, 4, "Squawk", a.squawk[0] ? a.squawk : "--");
    feet(buf, sizeof buf, a.gpsHeightFt);
    field(g, 1, 4, "GPS height", buf);
  }

  g.fillRoundRect(14, 428, 452, 44, 10, PANEL);
  g.drawRoundRect(14, 428, 452, 44, 10, RING_TEXT);
  g.setFont(&fonts::DejaVu18);
  g.setTextColor(TEXT);
  g.setTextDatum(textdatum_t::middle_center);
  g.drawString("Tap anywhere for radar", 240, 450);
}

// ---------------------------------------------------------------- weather

static constexpr uint32_t SUN = 0xFFD24A, MOON = 0xD8E2F0, CLOUD = 0xB4C2CC, RAIN = 0x4FA8FF;

// Fits a box 60 * k wide and high, centred on x, y.
static void weatherIcon(LGFX_Sprite& g, int x, int y, float k, int code, bool day, uint32_t back) {
  auto s = [k](float v) { return (int)lroundf(v * k); };
  auto sky = [&](float dx, float dy, float r) {
    int cx = x + s(dx), cy = y + s(dy);
    if (!day) {
      g.fillCircle(cx, cy, s(r), MOON);
      g.fillCircle(cx + s(r * 0.5f), cy - s(r * 0.35f), s(r * 0.85f), back);
      return;
    }
    g.fillCircle(cx, cy, s(r), SUN);
    for (int i = 0; i < 8; i++) {
      float c = cosf(i * 45 * RAD), n = sinf(i * 45 * RAD);
      g.drawWideLine(cx + c * s(r * 1.35f), cy + n * s(r * 1.35f), cx + c * s(r * 1.75f), cy + n * s(r * 1.75f),
                     std::max(1.0f, 1.4f * k), SUN);
    }
  };
  auto cloud = [&](float dy) {
    int cy = y + s(dy);
    g.fillCircle(x - s(14), cy + s(3), s(10), CLOUD);
    g.fillCircle(x - s(1), cy - s(5), s(14), CLOUD);
    g.fillCircle(x + s(15), cy + s(2), s(11), CLOUD);
    g.fillRect(x - s(14), cy + s(3), s(29), s(10) + 1, CLOUD);
  };

  if (code < 0) return;
  if (code <= 1) return sky(0, 0, 16);
  if (code == 2) {
    sky(12, -12, 11);
    return cloud(6);
  }
  if (code == 3) return cloud(0);
  if (code == 45 || code == 48) {
    for (int i = 0; i < 4; i++) {
      int in = i % 2 ? 6 : 0;
      g.drawWideLine(x - s(24 - in), y + s(-15 + i * 10), x + s(24 - in), y + s(-15 + i * 10),
                     std::max(1.0f, 2 * k), CLOUD);
    }
    return;
  }
  cloud(-8);
  if (code >= 95) {
    g.fillTriangle(x + s(4), y + s(6), x - s(9), y + s(19), x + s(1), y + s(19), SUN);
    g.fillTriangle(x - s(3), y + s(16), x + s(8), y + s(16), x - s(5), y + s(29), SUN);
    return;
  }
  bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  for (int i = -1; i <= 1; i++) {
    int px = x + s(i * 13), py = y + s(i ? 15 : 20);
    if (snow) g.fillCircle(px, py, std::max(2, s(3)), TEXT);
    else g.drawWideLine(px + s(2), py - s(5), px - s(2), py + s(5), std::max(1.0f, 1.5f * k), RAIN);
  }
}

// "2026-12-23" -> "Wed"
static const char* dayName(const char* date) {
  static const char* const NAMES[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  static const int SHIFT[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  int y, m, d;
  if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12) return "--";
  if (m < 3) y--;
  return NAMES[(y + y / 4 - y / 100 + y / 400 + SHIFT[m - 1] + d) % 7];
}

// A whole number and its unit, or "--" when the value is missing.
static void whole(char* buf, size_t n, float v, const char* unit) {
  if (isnan(v)) snprintf(buf, n, "--");
  else snprintf(buf, n, "%d%s", (int)lroundf(v), unit);
}

void drawWeather(LGFX_Sprite& g, const Weather& w, uint32_t nowMs) {
  char buf[64], a[12], b[12];
  g.fillScreen(BG);
  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu24);
  g.setTextColor(TEXT);
  g.drawString("Weather", 20, 12);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(DIM);
  g.setTextDatum(textdatum_t::bottom_center);
  g.drawString("Data: Open-Meteo.com   -   swipe right for radar", CX, 475);

  if (!w.valid) {
    g.setFont(&fonts::DejaVu18);
    g.setTextDatum(textdatum_t::middle_center);
    g.setTextColor(TEXT);
    g.drawString(w.failed ? "No weather yet, will retry" : "Getting the weather...", CX, CY);
    return;
  }

  int minutes = (nowMs - w.fetchedMs) / 60000;
  if (minutes < 1) strcpy(buf, "Updated just now");
  else snprintf(buf, sizeof buf, "Updated %d min ago", minutes);
  g.setTextDatum(textdatum_t::top_right);
  g.setTextColor(minutes >= 60 ? RED : DIM);
  g.drawString(buf, 460, 20);

  // Now
  weatherIcon(g, 76, 100, 1.5f, w.code, w.day, BG);
  g.setTextDatum(textdatum_t::top_left);
  g.setFont(&fonts::DejaVu56);
  g.setTextColor(TEXT);
  whole(buf, sizeof buf, w.temp, "");
  int tw = g.drawString(buf, 150, 50);
  g.drawCircle(150 + tw + 8, 62, 5, TEXT);                 // no degree sign in the font
  g.drawCircle(150 + tw + 8, 62, 4, TEXT);
  g.setFont(&fonts::DejaVu24);
  g.drawString("C", 150 + tw + 18, 54);
  g.setFont(&fonts::DejaVu18);
  g.setTextColor(ARM);
  drawFitted(g, weatherText(w.code), 150, 112, 310);
  g.setTextColor(DIM);
  g.setTextDatum(textdatum_t::top_right);
  whole(a, sizeof a, w.feels, "");
  snprintf(buf, sizeof buf, "Feels like %s", a);
  g.drawString(buf, 460, 58);
  whole(a, sizeof a, w.days[0].high, "");
  whole(b, sizeof b, w.days[0].low, "");
  snprintf(buf, sizeof buf, "High %s  Low %s", a, b);
  g.drawString(buf, 460, 82);

  // Conditions
  static const char* const POINTS[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  if (isnan(w.wind)) strcpy(buf, "--");
  else {
    int n = isnan(w.windFrom) ? 0 : snprintf(buf, sizeof buf, "%s ", POINTS[(int)((w.windFrom + 22.5f) / 45) % 8]);
    n += snprintf(buf + n, sizeof buf - n, "%d kt", (int)lroundf(w.wind));
    if (!isnan(w.gust)) snprintf(buf + n, sizeof buf - n, ", gusts %d", (int)lroundf(w.gust));
  }
  constexpr int LEFT = 24, RIGHT = 256, TOP = 150, STEP = 41, WIDE = 210;
  fieldAt(g, LEFT, TOP, "Wind from", buf, WIDE);
  whole(buf, sizeof buf, w.pressure, " hPa");
  fieldAt(g, RIGHT, TOP, "Sea-level pressure", buf, WIDE);
  if (isnan(w.visibility)) strcpy(buf, "--");
  else snprintf(buf, sizeof buf, w.visibility < 9950 ? "%.1f km" : "%.0f km", w.visibility / 1000);
  fieldAt(g, LEFT, TOP + STEP, "Visibility", buf, WIDE);
  whole(buf, sizeof buf, w.cloud, "%");
  fieldAt(g, RIGHT, TOP + STEP, "Cloud cover", buf, WIDE);
  whole(buf, sizeof buf, w.humidity, "%");
  fieldAt(g, LEFT, TOP + 2 * STEP, "Humidity", buf, WIDE);
  whole(buf, sizeof buf, w.dewPoint, "");
  fieldAt(g, RIGHT, TOP + 2 * STEP, "Dew point", buf, WIDE, !isnan(w.dewPoint));
  fieldAt(g, LEFT, TOP + 3 * STEP, "Sunrise", w.sunrise[0] ? w.sunrise : "--", WIDE);
  fieldAt(g, RIGHT, TOP + 3 * STEP, "Sunset", w.sunset[0] ? w.sunset : "--", WIDE);

  // The next three days
  for (int i = 1; i < Weather::DAYS; i++) {
    const ForecastDay& f = w.days[i];
    int x = 14 + (i - 1) * 154;
    g.fillRoundRect(x, 324, 144, 128, 10, PANEL);
    g.setTextDatum(textdatum_t::top_center);
    g.setFont(&fonts::DejaVu18);
    g.setTextColor(TEXT);
    g.drawString(dayName(f.date), x + 72, 331);
    weatherIcon(g, x + 72, 376, 0.75f, f.code, true, PANEL);
    whole(a, sizeof a, f.high, "");
    whole(b, sizeof b, f.low, "");
    snprintf(buf, sizeof buf, "%s / %s", a, b);
    g.drawString(buf, x + 72, 404);
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(RAIN);
    whole(a, sizeof a, f.rainChance, "%");
    snprintf(buf, sizeof buf, "Rain/snow %s", a);
    g.drawString(buf, x + 72, 430);
  }
}
