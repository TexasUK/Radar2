#pragma once
#include <stdint.h>
#include "aircraft.h"

// One entry of the OGN device database, as kept in PSRAM and flash.
struct __attribute__((packed)) GliderRecord {
  uint32_t id : 24;
  uint32_t tracked : 1, identified : 1, spare : 6;
  char model[22];
  char reg[10];
  char compNo[4];
};
static_assert(sizeof(GliderRecord) == 40, "stored in flash, so the size is fixed");

struct OgnReport {
  Aircraft plane;          // desc holds the kind of aircraft; fixMs is not set
  uint32_t id = 0;
  int secondOfDay = 0;     // UTC time of the position
};

// Reads one line from the glider network. False for anything that is not an
// aircraft position, or whose pilot has asked not to be tracked.
bool parseOgnLine(const char* line, OgnReport& out);

// Reads one line of the device database.
bool parseGliderLine(const char* line, GliderRecord& out);

// Adds the published name and model, honouring the owner's privacy choice.
// False if the aircraft must not be shown.
bool applyGliderRecord(const GliderRecord* record, Aircraft& a);
