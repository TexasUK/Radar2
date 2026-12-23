#pragma once
#include <string.h>

// Wi-Fi login and location. They start from config.h; anything chosen on the
// screen is saved in flash and used instead, until config.h is next changed.

struct Home {
  float lat = 0, lon = 0;
  char name[24] = "";          // the city, or empty when typed as coordinates
  bool set = false;
  bool sameSpot(const Home& o) const { return lat == o.lat && lon == o.lon && set == o.set; }
};

struct WifiLogin {
  char ssid[33] = "";
  char password[65] = "";
};

void settingsBegin();
Home homeNow();                // safe to call from any task
void saveHome(float lat, float lon, const char* name);
WifiLogin wifiLogin();
void saveWifiLogin(const WifiLogin& login);
