#pragma once
#include <stddef.h>
#include <stdint.h>

struct Route {
  enum State : uint8_t { NotAsked, Looking, Found, Unknown, Failed } state = NotAsked;
  char callsign[10] = "";
  char airline[40] = "";
  char from[36] = "", to[36] = "";       // e.g. "Shannon (SNN)"
  float fromLat = 0, fromLon = 0, toLat = 0, toLon = 0;

  // False when the aircraft is nowhere near the line between the two
  // airports, which means the database entry is probably out of date.
  bool plausibleAt(float lat, float lon) const;
};

// Only airline-style callsigns (three letters then a digit) have routes.
bool hasRoute(const char* callsign);
bool parseRoute(const char* json, size_t len, Route& out);

// Looks the route up in the background; call as often as you like.
void routeBegin();
Route routeFor(const char* callsign);
