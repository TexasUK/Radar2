#pragma once
#include <vector>
#include "aircraft.h"

// Downloads aircraft in the background so the display never stalls.
void feedBegin(bool enabled, float rangeKm);
void feedEnable(bool enabled);
void feedSetRange(float rangeKm);                  // refreshes straight away
bool feedTake(std::vector<Aircraft>& out);         // true when there is new data
uint32_t feedLastGoodMs();                         // 0 until the first success
const char* feedSource();
