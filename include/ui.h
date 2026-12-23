#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <vector>
#include "aircraft.h"
#include "airfields.h"
#include "route.h"
#include "weather.h"

struct RadarInfo {
  float rangeKm;
  float homeLat, homeLon;
  float sweepDeg;          // decorative arm, degrees from north
  bool showGround;
  Source mode;
  const Airfield* airfields;   // null to leave them off
  size_t airfieldCount;
  bool canZoomIn, canZoomOut;
  const char* message;     // shown across the radar when not null
  bool messageTap;         // the message can be tapped
  const char* source;      // feed credited at the bottom
  int32_t dataAgeS;        // seconds since the last good update
};

enum class Hit { Nothing, SwitchSource, ZoomIn, ZoomOut, Plane, Message };

void drawRadar(LGFX_Sprite& g, const std::vector<Aircraft>& list, const RadarInfo& info, uint32_t nowMs);

// What is under a touch, judged against the last radar drawn. For
// Hit::Plane, `hex` receives the aircraft's address.
Hit radarHit(int x, int y, char (&hex)[8]);

void drawDetails(LGFX_Sprite& g, const Aircraft& a, const Route& route, float homeLat, float homeLon,
                 int32_t lostForS, uint32_t nowMs);

// Draws text, shortened with ".." if it will not fit in maxW.
void drawFitted(LGFX_Sprite& g, const char* s, int x, int y, int maxW);

void drawWeather(LGFX_Sprite& g, const Weather& w, uint32_t nowMs);
