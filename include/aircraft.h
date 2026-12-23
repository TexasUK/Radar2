#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>

constexpr int32_t NO_VALUE = INT32_MIN;
constexpr float NO_TRACK = -1.0f;

struct Aircraft {
  char hex[8]       = "";
  char callsign[10] = "";
  char reg[12]      = "";
  char type[6]      = "";
  char desc[40]     = "";
  char owner[40]    = "";
  char squawk[6]    = "";
  char compNo[5]    = "";           // glider competition number
  float lat = 0, lon = 0;
  float track = NO_TRACK;           // degrees true
  int32_t heightFt    = NO_VALUE;   // barometric (1013 hPa)
  int32_t gpsHeightFt = NO_VALUE;
  int32_t speedKt     = NO_VALUE;
  int32_t climbFpm    = NO_VALUE;
  bool onGround = false;
  bool glider = false;
  bool fromOgn = false;             // Open Glider Network (FLARM and similar)
  uint32_t fixMs = 0;               // millis() when the position was true

  // Best available name. A glider-network aircraft with no published
  // registration is shown only by what it is, e.g. "Glider".
  const char* name() const {
    return callsign[0] ? callsign : reg[0] ? reg : fromOgn ? desc : hex;
  }
  // Barometric height, or GPS height when that is all there is.
  int32_t bestHeightFt() const { return heightFt != NO_VALUE ? heightFt : gpsHeightFt; }
  bool emergency() const;
};

struct Polar { float km; float bearing; };

// Distance and true bearing from one point to another.
Polar polarFrom(float lat1, float lon1, float lat2, float lon2);

// Where the aircraft should be now, carried forward along its track.
void positionNow(const Aircraft& a, uint32_t nowMs, float& lat, float& lon);

enum class Source : uint8_t { Adsb, Flarm, Both };

// Combines the two feeds. An aircraft in both is listed once.
void mergeAircraft(const std::vector<Aircraft>& adsb, const std::vector<Aircraft>& ogn,
                   Source source, std::vector<Aircraft>& out);

// Parses an ADSBexchange-v2 style reply. Returns false if it is not valid.
bool parseAircraft(const char* json, size_t len, uint32_t nowMs, std::vector<Aircraft>& out);
