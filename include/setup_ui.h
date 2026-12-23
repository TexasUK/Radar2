#pragma once
#include "ui.h"

// The settings screens: Wi-Fi and location. Call these only from loop().
enum class SetupPage : uint8_t { Closed, Menu, Networks, NetworkName, Password, Joining, Cities, Latitude, Longitude };

void setupOpen(SetupPage page);
SetupPage setupPage();                 // Closed when it is time to show the radar
void setupTap(int x, int y);
void setupSwipe(bool left);
void setupLoop();                      // follows scans and connections
void drawSetup(LGFX_Sprite& g);
