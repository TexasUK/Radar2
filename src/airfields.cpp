#include "airfields.h"
#include <algorithm>
#include <math.h>
#include "aircraft.h"

// The widest radar range at which each kind is still worth showing.
static float maxRange(AirfieldKind k) {
  return k == AF_LARGE ? 1000 : k == AF_SMALL ? 25 : 100;
}

void airfieldsNear(const Airfield* all, size_t count, float lat, float lon, float rangeKm,
                   std::vector<NearbyAirfield>& out) {
  out.clear();
  int32_t latI = lroundf(lat * 1e5f), latSpan = rangeKm / 111.0f * 1e5f + 1;
  for (size_t i = 0; i < count; i++) {
    const Airfield& a = all[i];
    if (abs(a.lat - latI) > latSpan || rangeKm > maxRange(a.kind)) continue;
    Polar p = polarFrom(lat, lon, a.lat / 1e5f, a.lon / 1e5f);
    if (p.km <= rangeKm) out.push_back({ &a, p.km, p.bearing });
  }
  std::sort(out.begin(), out.end(), [](const NearbyAirfield& a, const NearbyAirfield& b) {
    return a.field->kind != b.field->kind ? a.field->kind < b.field->kind : a.km < b.km;
  });
  if (out.size() > 60) out.resize(60);
}
