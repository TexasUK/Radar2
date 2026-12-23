#pragma once
#include <vector>
#include "aircraft.h"

// Live positions from the Open Glider Network, over one open connection.
void ognBegin(bool enabled, float rangeKm);
void ognEnable(bool enabled);
void ognSetRange(float rangeKm);
bool ognTake(std::vector<Aircraft>& out);   // true when there is new data
uint32_t ognLastHeardMs();                  // 0 until connected
