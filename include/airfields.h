#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>

enum AirfieldKind : uint8_t { AF_LARGE, AF_MEDIUM, AF_GLIDING, AF_SMALL };

// One record of data/airfields.bin, read directly from flash.
struct __attribute__((packed)) Airfield {
  int32_t lat, lon;        // degrees x 100000
  AirfieldKind kind;
  char name[23];
};
static_assert(sizeof(Airfield) == 32, "must match tools/make_airfields.py");

struct NearbyAirfield { const Airfield* field; float km, bearing; };

// Airfields worth naming at this scale, most important first.
void airfieldsNear(const Airfield* all, size_t count, float lat, float lon, float rangeKm,
                   std::vector<NearbyAirfield>& out);
