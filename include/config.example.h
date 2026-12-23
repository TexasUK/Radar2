// Copy this file to config.h, in this folder. Wi-Fi and location can be filled in
// there, or left as they are and chosen on the screen.
// config.h is ignored by git, so your password and position stay private.
// Everything you are likely to want to change is in this file.
#pragma once

// ---- Wi-Fi (2.4 GHz only: the ESP32-S3 has no 5 GHz radio) ----
#define WIFI_SSID      "your-wifi-name"
#define WIFI_PASSWORD  "your-wifi-password"

// ---- Your location, decimal degrees (west and south are negative) ----
#define HOME_LAT   0.0000
#define HOME_LON   0.0000

// ---- Radar scale: distance in km from the centre to the outer ring ----
// The + and - buttons step through this list. Five rings are drawn, so
// multiples of 5 give round ring labels. Keep it ascending; 460 km is the
// most the data feeds allow.
#define RANGE_STEPS_KM     { 5, 10, 25, 50, 100, 200, 400 }
#define DEFAULT_RANGE_KM   50      // first boot only; the last one used is remembered

// ---- Display ----
#define SWEEP_SECONDS      6.0f    // time for one turn of the (decorative) arm
#define BRIGHTNESS         200     // backlight, 0-255
#define SCREEN_ROTATION    0       // 0-3, quarter turns, to suit how it is mounted
#define SHOW_AIRFIELDS     true    // small airfield names on the radar
#define SHOW_ON_GROUND     false   // true also shows taxiing and parked aircraft

// ---- Data ----
// Both feeds allow personal, non-commercial use. adsb.fi's limit is one
// request per second, so do not go below 2000.
#define POLL_INTERVAL_MS   5000
