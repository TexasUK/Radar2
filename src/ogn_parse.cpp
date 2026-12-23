#include "ogn_parse.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* const KINDS[16] = {
  "Aircraft", "Glider", "Tow plane", "Helicopter", "Parachutist", "Drop plane",
  "Hang glider", "Paraglider", "Light aircraft", "Jet", "Aircraft", "Balloon",
  "Airship", "Drone", nullptr, nullptr            // the last two are ground equipment
};

// Reads n digits; -1 if any is not a digit.
static int digits(const char* s, int n) {
  int v = 0;
  while (n--) {
    if (!isdigit((uint8_t)*s)) return -1;
    v = v * 10 + *s++ - '0';
  }
  return v;
}

// Degrees and minutes as D..DMM.mm, plus the extra thousandths digit.
static bool angle(const char* s, int degDigits, int extra, float& out) {
  int d = digits(s, degDigits), m = digits(s + degDigits, 2), h = digits(s + degDigits + 3, 2);
  if (d < 0 || m < 0 || h < 0 || s[degDigits + 2] != '.') return false;
  out = d + (m + h / 100.0f + extra / 1000.0f) / 60.0f;
  return true;
}

bool parseOgnLine(const char* line, OgnReport& out) {
  if (line[0] == '#') return false;
  const char* to = strchr(line, '>');
  const char* p = strstr(line, ":/");
  const char* id = strstr(line, " id");
  if (!to || !p || !id || id < p) return false;
  if (!strncmp(to + 1, "OGADSB", 6)) return false;      // relayed ADS-B: the other feed has it
  p += 2;

  // HHMMSSh DDMM.mmN / DDDMM.mmE ' CCC/SSS /A=AAAAAA
  size_t len = strlen(p);
  if (len < 45 || p[6] != 'h' || strncmp(p + 33, "/A=", 3)) return false;
  int hh = digits(p, 2), mm = digits(p + 2, 2), ss = digits(p + 4, 2);
  if (hh < 0 || mm < 0 || ss < 0) return false;

  // idFFAAAAAA: flags and address. Naviter's have two more digits of flags.
  char* end;
  uint64_t code = strtoull(id + 3, &end, 16);
  int hexDigits = end - (id + 3);
  if (hexDigits != 8 && hexDigits != 10) return false;
  uint8_t flags = code >> (hexDigits == 10 ? 32 : 24), type = (flags >> 2) & 0x0F;
  if (flags & 0xC0) return false;                        // stealth or no-tracking is set
  if (!KINDS[type]) return false;

  int latExtra = 0, lonExtra = 0;
  if (const char* w = strstr(p, "!W"))
    if (isdigit((uint8_t)w[2]) && isdigit((uint8_t)w[3])) { latExtra = w[2] - '0'; lonExtra = w[3] - '0'; }

  Aircraft a;
  if (!angle(p + 7, 2, latExtra, a.lat) || !angle(p + 16, 3, lonExtra, a.lon)) return false;
  if (a.lat > 90 || a.lon > 180) return false;
  if (p[14] == 'S') a.lat = -a.lat;
  if (p[24] == 'W') a.lon = -a.lon;
  int course = digits(p + 26, 3), speed = digits(p + 30, 3);
  if (course < 0 || speed < 0) return false;
  a.speedKt = speed;
  if (speed > 0) a.track = course % 360;
  a.gpsHeightFt = atoi(p + 36);                          // above mean sea level

  for (const char* t = strchr(p, ' '); t; t = strchr(t + 1, ' ')) {
    char* stop;
    if (!strncmp(t, " FL", 3) && isdigit((uint8_t)t[3])) a.heightFt = lroundf(strtof(t + 3, nullptr) * 100);
    else if (t[1] == '+' || t[1] == '-') {
      long v = strtol(t + 1, &stop, 10);
      if (!strncmp(stop, "fpm", 3)) a.climbFpm = v;
    }
  }

  out.id = code & 0xFFFFFF;
  out.secondOfDay = hh * 3600 + mm * 60 + ss;
  snprintf(a.hex, sizeof a.hex, "%06x", (unsigned)out.id);
  strcpy(a.desc, KINDS[type]);
  a.fromOgn = true;
  a.glider = type == 1;
  a.onGround = speed <= 8 && (a.climbFpm == NO_VALUE || abs(a.climbFpm) <= 100);
  out.plane = a;
  return true;
}

// Copies one quoted field and moves past its comma.
template <size_t N>
static bool quoted(const char*& s, char (&dst)[N]) {
  if (*s != '\'') return false;
  size_t n = 0;
  for (s++; *s && *s != '\''; s++)
    if (n < N - 1 && (uint8_t)*s < 0x80) dst[n++] = *s;
  dst[n] = 0;
  if (*s != '\'') return false;
  s++;
  if (*s == ',') s++;
  return true;
}

bool parseGliderLine(const char* s, GliderRecord& out) {
  // 'F','DD1234','ASK 21','G-ABCD','K21','Y','Y'
  char type[4], id[8], yes[4], named[4];
  memset(&out, 0, sizeof out);
  char model[22], reg[10], comp[4];
  if (!quoted(s, type) || !quoted(s, id) || !quoted(s, model) || !quoted(s, reg) ||
      !quoted(s, comp) || !quoted(s, yes) || !quoted(s, named)) return false;
  char* end;
  unsigned long v = strtoul(id, &end, 16);
  if (strlen(id) != 6 || *end) return false;
  out.id = v;
  out.tracked = yes[0] == 'Y';
  out.identified = named[0] == 'Y';
  strcpy(out.model, model);
  strcpy(out.reg, reg);
  strcpy(out.compNo, comp);
  return true;
}

bool applyGliderRecord(const GliderRecord* r, Aircraft& a) {
  if (!r) return true;
  if (!r->tracked) return false;
  if (!r->identified) return true;
  strcpy(a.reg, r->reg);
  strcpy(a.compNo, r->compNo);
  if (r->model[0]) strcpy(a.desc, r->model);
  return true;
}
