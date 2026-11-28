# ESP32 E-Paper Weather Station

Independent open-source firmware for the **Elecrow CrowPanel ESP32-S3
5.79-inch black-and-white e-paper display, 792 × 272**, together with reusable
ESP32-C3 Super Mini sensor nodes. The station combines Internet weather data,
a local DHT11 and up to eight dual-sensor remote nodes. It can also work as an
offline monochrome picture frame.

**Project website and USB installers:** https://weather-station.lepczynski.it/  
**Repository:** https://github.com/lepczynski-cloud/esp32-e-paper-weather-station

Current source version: **4.3.0**

## What version 4.3 changes

- Physical buttons remain active during first-run setup.
- MENU immediately returns to weather and starts a refresh.
- EXIT opens the gallery even before Wi-Fi or weather has been configured.
- A short rotary click opens the information page.
- A 2.5-second rotary hold opens the temporary management AP.
- The management page and ten default pictures are embedded in the application
  firmware. A missing, empty or damaged LittleFS partition no longer blocks the
  setup page or the built-in gallery. The firmware also mounts the custom
  filesystem partition explicitly by its `littlefs` label.
- The setup AP password and web administrator password are generated
  independently, stored in NVS and displayed clearly on the setup screen.
- The local management page is responsive and has Dashboard, Settings, Gallery
  and Project tabs.
- The phone dashboard shows current weather, forecast and sensor state and can
  trigger a refresh or change the device screen.
- The information and setup screens contain QR codes for the local panel and
  the public project website. The normal weather screen has no QR code.
- Configured remote sensor rows remain visible. Failed reads show a crossed
  sensor symbol and `--`, never `LIVE` or `CACHE` labels.

## Repository layout

```text
firmware/station/       ESP32-S3 station, e-paper, local sensor, gallery, portal
firmware/sensor-node/   Generic ESP32-C3 node with two DHT11 inputs
web/                    Public static website, installers and USB provisioner
assets/                 Credited source-photo list for the default gallery
scripts/                Static-site build, validation and firmware packaging
PHOTO_CREDITS.md        Image authors, source pages and usage terms
SECURITY.md             Local-network and credential guidance
THIRD_PARTY_NOTICES.md  Library, service and photo notices
```

## Hardware and wiring

### Main station

- Elecrow CrowPanel ESP32-S3 5.79-inch black-and-white e-paper display
- 8 MB flash and PSRAM configuration used by the board
- One external DHT11 breakout module at the station
- USB power

| Main ESP32-S3 | Function |
| --- | --- |
| GPIO8 | Local DHT11 DATA |
| 3V3 / GND | Local DHT11 power |
| GPIO12 / GPIO11 | E-paper SCK / MOSI |
| GPIO45 / GPIO46 | E-paper CS / DC |
| GPIO47 / GPIO48 | E-paper reset / busy |
| GPIO7 | E-paper power |
| GPIO2 | MENU, weather and immediate refresh |
| GPIO1 | EXIT, gallery and next picture |
| GPIO5 | Rotary click, info page or long-hold AP |
| GPIO6 / GPIO4 | Rotary previous / next |

### Remote ESP32-C3 node

Each ESP32-C3 Super Mini can serve two independent DHT11 modules.

| ESP32-C3 | DHT11 #1 | DHT11 #2 |
| --- | --- | --- |
| 3V3 | VCC | VCC |
| GND | GND | GND |
| GPIO4 | DATA | not connected |
| GPIO5 | not connected | DATA |

A bare four-pin DHT11 needs its own 4.7–10 kΩ pull-up between DATA and 3V3.
Many three-pin breakout boards already contain the resistor and a power LED.
The LED can be electrically disconnected if constant illumination is not
wanted. Never join the two DATA wires. Keep an outdoor sensor shaded,
ventilated and protected from direct rain.

## Build locally with CLion and PlatformIO

Open each `platformio.ini` as a separate CLion project.

The default photo sources are downloaded and converted before the station is
compiled:

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
python3 scripts/embed_station_assets.py

pio run -d firmware/station
pio run -d firmware/station -t upload

pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

The station's PlatformIO pre-build hook regenerates the embedded portal and
gallery headers. `prepare_gallery.py` must be run first in a fresh local clone.
`scripts/build_pages.sh` performs both steps for the hosted build.

A full first installation uses the custom 8 MB partition table. An application
update preserves NVS and the existing LittleFS gallery. The built-in portal
and default gallery are part of the application binary and do not depend on a
separate `uploadfs` operation.

## First startup and local management

On first startup the station creates:

```text
SSID: Epaper-Setup-XXXXXX
Setup Wi-Fi password: generated per device
Web username: admin
Web password: a different generated password
Management URL: http://192.168.4.1/
```

Both passwords and two QR codes are shown on the e-paper setup page. Connect a
phone or computer to the setup AP, open the URL and authenticate with the web
username and **web password**, not the AP password.

After configuration, the AP is off by default. Hold the rotary push button for
about 2.5 seconds to open it again for 10 minutes. A short click shows the
information page with firmware version, home-network IP, location, intervals,
node count and QR codes. It does not disclose stored home Wi-Fi or node API
passwords.

### Local phone panel

The embedded page is designed for desktop and mobile browsers:

- **Dashboard:** current weather, forecast, local and remote sensors, device
  mode, last error and gallery position.
- **Controls:** refresh weather and sensors, show weather, show gallery,
  previous/next picture and show the information page.
- **Settings:** home Wi-Fi, location, timezone, refresh intervals, boot mode,
  separate setup and administrator passwords, and up to eight remote nodes.
- **Gallery:** upload, convert, delete and restore images.
- **Project:** version, device ID, project links and QR code.

The page is embedded in flash, so the former
`{"error":"Portal filesystem unavailable"}` failure cannot occur merely
because LittleFS was not uploaded.

### Why the local panel uses HTTP

The panel is intentionally served only from a temporary WPA2-protected AP and
is not intended for public exposure. HTTPS on a local IP would require an
embedded device certificate. A self-signed certificate is not trusted by a
normal phone and produces a browser security warning unless its CA is manually
installed. The project therefore keeps the short-lived local HTTP panel,
separates the AP and administrator passwords, checks request origin and write
headers, and closes the configured AP after 10 minutes. Never expose it by
port forwarding, a public tunnel or public reverse proxy.

## Buttons and operating modes

| Control | Action |
| --- | --- |
| MENU, GPIO2 | Switch to weather and immediately refresh all data |
| EXIT, GPIO1 | Open gallery, then advance one image per press |
| Rotary short click, GPIO5 | Toggle station information page |
| Rotary hold 2.5 s, GPIO5 | Open/reopen setup AP and show credentials |
| Rotary previous/next, GPIO6/GPIO4 | Change image or remote-sensor page |
| Restart | Weather by default, or gallery if configured |

The gallery works without home Wi-Fi, Internet access or a mounted LittleFS
partition. Images change every 30 minutes by default. The interval is editable.

## Weather and update cycle

The station uses Open-Meteo for current weather, forecast, precipitation
probability and air quality. No API key is required for eligible use under the
provider's current terms. Pressure shown on the display comes from the weather
service, not from a physical local barometer.

Default cycle:

1. Read the local DHT11, with up to four attempts and 2.2-second spacing.
2. Enable Wi-Fi.
3. Synchronize time when required.
4. Fetch current weather, forecast, rain probability and air quality.
5. Query every enabled ESP32-C3 node.
6. Retry a remote node up to three times before marking its readings missing.
7. Store the last valid online weather in NVS.
8. Refresh the e-paper.
9. Turn station Wi-Fi off until the next scheduled cycle, unless always-on mode
   was explicitly enabled.

Default intervals are 60 minutes for weather, 60 minutes for sensors and 30
minutes for gallery rotation.

## Multiple ESP32-C3 sensor nodes

The same firmware is used for greenhouse, garage, garden or other nodes. A C3
never starts a setup AP and never requests DHCP. Its name, sensor labels,
unique static IPv4 address, gateway, subnet, DNS, home Wi-Fi and API password
are provisioned over physical USB from the public website.

Example for a `192.168.100.0/24` LAN only:

| Node | Static address | Sensor labels |
| --- | --- | --- |
| Greenhouse | `192.168.100.60` | Inside / Outside |
| Garage | `192.168.100.61` | Room / Attic |
| Garden | `192.168.100.62` | North / South |

Choose unused addresses in your own subnet and preferably keep them outside the
router's DHCP allocation range. Add the same IP, API user/password and labels
to the station Settings tab.

The station calls:

```text
GET http://NODE_IP/api/v1/readings
```

using HTTP Basic Authentication inside the trusted LAN. A node performs up to
four DHT11 attempts, caches the resulting sample for 30 seconds, and uses Wi-Fi
modem sleep while waiting for the next request. It exposes only authenticated
health and reading endpoints, with no remote network-configuration route.

## Default gallery and image rights

Cloudflare downloads ten selected Unsplash photographs during the build,
converts them to high-contrast one-bit 792 × 272 EPD frames and embeds them in
the station application. Subjects include a hacker scene, electric guitar,
Colosseum, Tokyo, Mount Fuji, Earth, a cat, lighthouse, racing cars and the
Moon. The source photographs are not committed to Git. Credits and terms are
listed in [PHOTO_CREDITS.md](PHOTO_CREDITS.md).

Users can upload additional JPG, PNG or WebP files through the local panel.
Conversion takes place in the browser and the one-bit result is stored locally
in LittleFS. Up to 30 images are supported.

## License and provenance

The station source is GPL-3.0-only because it links to GxEPD2. The standalone
ESP32-C3 node source is MIT licensed in `firmware/sensor-node/LICENSE`. Photos
retain their upstream usage terms.

The firmware is an independent implementation for the documented hardware
pinout. It does not redistribute Elecrow example source files, demo bitmaps,
icons or fonts. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and
[SECURITY.md](SECURITY.md).
