# Aircraft radar for the Guition ESP32-4848S040

A live radar screen for the aircraft around you, on a 480 x 480 touch display.
It shows airliners and light aircraft from ADS-B, and gliders from the Open
Glider Network (FLARM and similar), over Wi-Fi. No radio receiver, account or
API key is needed. Tap an aircraft for its height, speed, type and destination,
or swipe left for the local weather.

**Not for navigation or collision avoidance.**

<img width="3000" height="4000" alt="IMG_20261223_204939" src="https://github.com/user-attachments/assets/3415334c-d44b-46f8-81cc-f35acd4e2d6a" />
<img width="3000" height="4000" alt="IMG_20261224_081308" src="https://github.com/user-attachments/assets/b19dd21a-0ea8-4d8c-80bc-b3e3717d99fa" />
<img width="3000" height="4000" alt="IMG_20261224_081300" src="https://github.com/user-attachments/assets/16872b9c-94a3-4a53-ab1f-258d01536d90" />

## What you need
- A Guition ESP32-4848S040 board (ESP32-S3, 16 MB flash, 8 MB PSRAM) - https://www.aliexpress.com/item/1005011940029446.html?src=google&src=google&albch=shopping&acnt=603-455-9033&isdl=y&slnk=&plac=&mtctp=&albbt=Google_7_shopping&aff_platform=google&aff_short_key=_oFgTQeV&gclsrc=aw.ds&albagn=888888&ds_e_adid=&ds_e_matchtype=&ds_e_device=c&ds_e_network=x&ds_e_product_group_id=&ds_e_product_id=en1005011940029446&ds_e_product_merchant_id=5851471332&ds_e_product_country=GB&ds_e_product_language=en&ds_e_product_channel=online&ds_e_product_store_id=&ds_url_v=2&albcp=23634837834&albag=&isSmbAutoCall=false&needSmbHouyi=false&gad_source=1&gad_campaignid=23634872088&gbraid=0AAAABCRFad968SY3V28LMzCOB7YccSOwr&gclid=Cj0KCQiAorPZBhDGARIsALE1dIYrNr2u573BkHrD7B5XOUw_ch6_JrUOZ2RpNkIHPVmPOwoSAIPFdeMaAm-jEALw_wcB
The pins and display timings are set for this board only.
- A USB-C data cable.
- A 2.4 GHz Wi-Fi network with internet access.
- [VS Code](https://code.visualstudio.com) with the
  [PlatformIO](https://platformio.org) extension, or PlatformIO on the command line.

## Set up
1. Open this folder in VS Code with PlatformIO.
2. Copy `include/config.example.h` to `include/config.h`. You can fill in your Wi-Fi
   and location there, or leave them and choose both on the screen.
3. Plug the board in by USB-C and press Upload. The first build downloads the
   ESP32 tools, so it takes a while.

Or from the command line, in this folder:

```
pio run -t upload           # build and upload
pio device monitor          # serial messages, 115200 baud
```

If the upload cannot connect, hold BOOT, tap RESET, release BOOT and try again.

### First start
If Wi-Fi is not set, the board lists the networks it can find. Pick one and type
the password. It then asks for a location: pick a city, or choose **Enter
coordinates** to put the radar exactly where you are. Coordinates are in decimal
degrees, as shown by most online maps, with a minus sign for south and west.

### Settings in the code
Wi-Fi and location can be changed on the screen. Everything else you are likely to
change is in `include/config.h`. Upload again after
editing it.

| Setting | What it does |
|---|---|
| `WIFI_SSID`, `WIFI_PASSWORD` | Your Wi-Fi network, 2.4 GHz only (optional) |
| `HOME_LAT`, `HOME_LON` | Centre of the radar, in decimal degrees; west and south are negative (optional) |
| `RANGE_STEPS_KM` | Ranges the - and + buttons step through, ascending, 460 km at most |
| `DEFAULT_RANGE_KM` | Range on first boot; after that the last one used is remembered |
| `SWEEP_SECONDS` | Time for one turn of the sweeping arm |
| `BRIGHTNESS` | Backlight, 0 to 255 |
| `SCREEN_ROTATION` | 0 to 3 quarter turns, to suit the mounting |
| `SHOW_AIRFIELDS` | Airfield names on the radar |
| `SHOW_ON_GROUND` | Also show taxiing and parked aircraft |
| `POLL_INTERVAL_MS` | Time between ADS-B updates; do not go below 2000 |

A Wi-Fi network or location chosen on the screen is used instead of the one in
`config.h`, until you change that setting in `config.h` and upload again.

### Updating from the first version
Keep your own `include/config.h`: copy it over the one here, then upload. The
old file works as it is.

## Use
- **- and +** zoom out and in. The last range is remembered.
- **Tap an aircraft** for its details, and tap anywhere to go back.
- **Swipe left** on the radar for the weather at your location, and swipe right to
  return.
- **Swipe right** on the radar for settings, to change the Wi-Fi network or location.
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
- **Settings**: range, the ADS-B/FLARM choice, and any Wi-Fi network and location
  chosen on the screen.
- Destinations are held in memory only, because the route data may not be copied.

## Privacy
- A Wi-Fi password typed on the screen is saved on the board unencrypted. Before
  giving the board away, erase it with `pio run -t erase`.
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
| "Wi-Fi not available" | The board keeps trying. Tap the message to choose another network; it must be 2.4 GHz |
| Your network is not listed | Tap "Scan again", or "Other..." to type the name of a hidden network |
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
| `src/main.cpp` | Start-up, touch and the main loop |
| `src/ui.cpp` | Draws the radar, details and weather screens |
| `src/feed.cpp` | Fetches ADS-B data, switching feed after repeated failures |
| `src/ogn.cpp`, `src/ogn_parse.cpp` | Open Glider Network connection and glider names |
| `src/route.cpp` | Looks up destinations |
| `src/setup_ui.cpp` | Settings screens: Wi-Fi, location and keyboard |
| `src/net.cpp` | Joins, scans for and tries Wi-Fi networks |
| `src/settings.cpp` | Saves the Wi-Fi network and location |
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
