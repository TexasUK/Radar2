# Aircraft radar for the Guition ESP32-4848S040

A live radar screen for the aircraft around you, on a 480 x 480 touch display.
It shows airliners and light aircraft from ADS-B, and gliders from the Open
Glider Network (FLARM and similar), over Wi-Fi. No radio receiver, account or
API key is needed. Tap an aircraft for its height, speed, type and destination,
or swipe left for the local weather.

**Not for navigation or collision avoidance.**

## What you need
- A Guition ESP32-4848S040 board (ESP32-S3, 16 MB flash, 8 MB PSRAM). The pins
  and display timings are set for this board only.
- A USB-C data cable.
- A 2.4 GHz Wi-Fi network with internet access.
- [VS Code](https://code.visualstudio.com) with the
  [PlatformIO](https://platformio.org) extension, or PlatformIO on the command line.

## Set up
1. Open this folder in VS Code with PlatformIO.
2. Copy `include/config.example.h` to `include/config.h`, then edit the copy: Wi-Fi
   name and password, then `HOME_LAT` and `HOME_LON`.
3. Plug the board in by USB-C and press Upload. The first build downloads the
   ESP32 tools, so it takes a while.

Or from the command line, in this folder:

```
pio run -t upload           # build and upload
pio device monitor          # serial messages, 115200 baud
```

If the upload cannot connect, hold BOOT, tap RESET, release BOOT and try again.

### Settings
Everything you are likely to change is in `include/config.h`. Upload again after
editing it.

| Setting | What it does |
|---|---|
| `WIFI_SSID`, `WIFI_PASSWORD` | Your Wi-Fi network, 2.4 GHz only |
| `HOME_LAT`, `HOME_LON` | Centre of the radar, in decimal degrees; west and south are negative |
| `RANGE_STEPS_KM` | Ranges the - and + buttons step through, ascending, 460 km at most |
| `DEFAULT_RANGE_KM` | Range on first boot; after that the last one used is remembered |
| `SWEEP_SECONDS` | Time for one turn of the sweeping arm |
| `BRIGHTNESS` | Backlight, 0 to 255 |
| `SCREEN_ROTATION` | 0 to 3 quarter turns, to suit the mounting |
| `SHOW_AIRFIELDS` | Airfield names on the radar |
| `SHOW_ON_GROUND` | Also show taxiing and parked aircraft |
| `POLL_INTERVAL_MS` | Time between ADS-B updates; do not go below 2000 |

### Updating from the first version
Keep your own `include/config.h`: copy it over the one here, then upload. The
old file works as it is.

## Use
- **- and +** zoom out and in. The last range is remembered.
- **Tap an aircraft** for its details, and tap anywhere to go back.
- **Swipe left** on the radar for the weather at your location, and swipe right to
  return.
- **Top-right button** switches between ADS-B, FLARM and Both, and is remembered.
- **Airfield names** are in blue-grey. Small strips appear at 25 km and closer,
  gliding sites and medium airfields up to 100 km, large airports at every range.
- Gliders have their own symbol, with long wings.
- North is at the top. The sweeping arm is decorative.
- Colours show height: amber below 5,000 ft, yellow-green to 20,000 ft, blue
  above. Red means an emergency squawk (7500, 7600 or 7700).
- On a crowded screen some labels are left out; those aircraft can still be tapped.

## About the figures
- Height is barometric, on the 1013 hPa standard setting, so near the ground it
  differs from height on the local QNH. GPS height is also on the details screen.
- FLARM aircraft report GPS height above sea level, and it is labelled as that.
- FLARM mode shows everything the Open Glider Network hears, which includes
  PilotAware, FANET and other trackers as well as FLARM.
- Destinations are looked up by callsign in a volunteer database, not taken from
  the airline. Some are missing or out of date. The screen says so when the
  aircraft is nowhere near the route.
- Speed is ground speed in knots.
- ADS-B positions refresh every 5 seconds; FLARM reports are shown as they
  arrive. Both are carried forward along each track in between.
- The weather is a forecast model's estimate for your location, not a reading from
  a nearby station or an airfield report. It is downloaded when you open the
  screen, and every 15 minutes while it stays open.
- Only aircraft seen by the volunteer receiver networks appear. Some gliders
  and light aircraft carry nothing that can be seen, or are out of coverage.

## What is stored on the board
- **Airfields**: 48,000 worldwide, built into the program from `data/airfields.bin`.
  To refresh the list, download
  [airports.csv](https://davidmegginson.github.io/ourairports-data/airports.csv),
  run `python tools/make_airfields.py airports.csv` (needs Python 3) and upload again.
- **Glider names**: downloaded once and saved to flash, then refreshed weekly.
  The picture may stutter for up to a minute while it saves. Until it is loaded,
  gliders show only as "Glider".
- **Settings**: range and the ADS-B/FLARM choice.
- Destinations are held in memory only, because the route data may not be copied.

## Privacy
- `include/config.h` holds your Wi-Fi password and home position in plain text,
  and the compiled files in `.pio` contain them too. Git ignores both, but if you
  share the folder another way, such as a zip, leave out `include/config.h` and
  `.pio`.
- The board sends your home position to the aircraft data services, to ask what
  is nearby. The weather service is sent it rounded to about 1 km, and only when
  you open the weather screen. The connection to the Open Glider Network is not encrypted, and the
  HTTPS connections do not check the server's certificate.

## If something is wrong
| Symptom | Try |
|---|---|
| Stuck on "Connecting to Wi-Fi" | Check the name and password; the network must be 2.4 GHz |
| "Waiting for aircraft data" stays | Open the serial monitor (115200) to see the feed's error |
| "No update for ... s" in red | The data has stopped arriving; the board keeps retrying. Check the Wi-Fi, then the serial monitor |
| No gliders appear | Check it is a flying day, zoom out, then look in the serial monitor for "glider network" and "glider list" messages |
| "No weather yet, will retry" | Check the Wi-Fi, then look in the serial monitor for "weather" messages |
| Picture flickers or drifts | Lower `freq_write` in `include/board.h` to 10000000 |
| Picture is sideways | Change `SCREEN_ROTATION` in `config.h` |
| "PSRAM not found" | Check the PSRAM settings in `platformio.ini` are unchanged |

## How the code is arranged
| File | Job |
|---|---|
| `src/main.cpp` | Start-up, touch, saved settings and the main loop |
| `src/ui.cpp` | Draws the radar, details and weather screens |
| `src/feed.cpp` | Fetches ADS-B data, switching feed after repeated failures |
| `src/ogn.cpp`, `src/ogn_parse.cpp` | Open Glider Network connection and glider names |
| `src/route.cpp` | Looks up destinations |
| `src/weather.cpp` | Fetches the weather |
| `src/aircraft.cpp` | Reads ADS-B replies, merges the two sources, works out positions |
| `src/airfields.cpp` | Picks the airfields to name at each range |
| `include/board.h` | Pins and display timings |

The two feeds, the route look-ups and the weather run as background tasks, so slow replies do
not hold up the display. PlatformIO downloads the libraries, LovyanGFX and
ArduinoJson, by itself.

## Data
Aircraft data comes from [adsb.fi](https://adsb.fi), falling back to
[adsb.lol](https://adsb.lol). adsb.fi is for personal, non-commercial use and
asks to be credited, which the radar screen does. FLARM data comes from the
[Open Glider Network](https://www.glidernet.org) under the ODbL licence. Owners who
have opted out of tracking are not shown, and those who opted out of being
identified are shown without a name. Routes come from
[adsbdb.com](https://www.adsbdb.com); the route data is the work of David Taylor,
Edinburgh and Jim Mason, Glasgow. Airfields come from
[OurAirports](https://ourairports.com). Weather data comes from
[Open-Meteo](https://open-meteo.com) under the CC BY 4.0 licence; its free service
is for non-commercial use.

## Licence
The code is released under the GNU General Public License v3.0; see
[LICENSE](LICENSE). The aircraft, glider, route and weather data is not covered by it and
stays under each provider's own terms, described above.
