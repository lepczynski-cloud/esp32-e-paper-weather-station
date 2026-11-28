# ESP32 E-Paper Weather Station

Independent open-source firmware for the **Elecrow CrowPanel ESP32-S3
5.79-inch black-and-white e-paper display, 792 x 272**, together with reusable
ESP32-C3 Super Mini sensor nodes. The station combines Internet weather data,
a local DHT11, up to eight dual-sensor remote nodes and an offline monochrome
picture gallery.

**Project website and USB installers:** https://weather-station.lepczynski.it/  
**Repository:** https://github.com/lepczynski-cloud/esp32-e-paper-weather-station

Current source version: **4.4.0**

## What version 4.4 changes

- The phone dashboard stays available on the home LAN by station IP and its
  unique `weather-station-xxxxxx.local` hostname.
- The fallback hotspot is separate from the management server. It starts only
  for first setup, after a failed home Wi-Fi connection, or on a long rotary
  press.
- Weather and sensor schedules keep running in weather, gallery and information
  modes. Background updates never force the e-paper out of gallery mode.
- The station remains connected to home Wi-Fi with modem sleep instead of
  disabling the radio between updates.
- ESP32-C3 nodes use DHCP and unique `.local` hostnames by default. Optional
  static IPv4 remains available as an advanced setting.
- Node communication uses a per-device 256-bit secret and HMAC-SHA256 request
  signatures. The secret is never transmitted in an HTTP request.
- USB setup downloads a `.node.json` pairing profile. Importing the profile in
  the station replaces manual copying of addresses and passwords.
- Each sensor node samples DHT11 modules in the background and returns cached
  measurements immediately, so one unavailable DHT11 cannot block the station
  web panel for several seconds.
- The image tool accepts JPG/JPEG, PNG and WebP files up to 25 MB. It reads image
  orientation, centre-crops, resizes to 792 x 272 and converts to a one-bit EPD
  file in the browser. Source dimensions do not need to match the display.
- Configured sensors remain visible if data is missing. Their labels stay on
  screen and the value becomes a crossed sensor symbol with `--`.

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

Both ESP32 applications live in this repository. Open each `platformio.ini` as
an independent CLion and PlatformIO project.

## Hardware and wiring

### Main station

- Elecrow CrowPanel ESP32-S3 5.79-inch black-and-white e-paper display
- 8 MB flash and PSRAM configuration used by the board
- One optional DHT11 breakout module at the station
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
| GPIO5 | Rotary click and long-press action |
| GPIO6 / GPIO4 | Rotary previous / next |

### Remote ESP32-C3 node

Each ESP32-C3 Super Mini supports two independent DHT11 modules.

| ESP32-C3 | DHT11 #1 | DHT11 #2 |
| --- | --- | --- |
| 3V3 | VCC | VCC |
| GND | GND | GND |
| GPIO4 | DATA | not connected |
| GPIO5 | not connected | DATA |

A bare four-pin DHT11 needs its own 4.7 to 10 kOhm pull-up resistor between
DATA and 3V3. Many three-pin breakout boards already contain the resistor and a
power LED. The LED can be electrically disconnected if constant illumination
is not wanted. Never join the two DATA wires. Keep an outdoor sensor shaded,
ventilated and protected from direct rain.

## Local build with CLion and PlatformIO

From the repository root:

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
python3 scripts/embed_station_assets.py

pio run -d firmware/station
pio run -d firmware/station -t upload

pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

The station pre-build hook embeds the management page and ten generated EPD
frames in the application. First-run setup and the built-in gallery therefore
do not depend on LittleFS. LittleFS stores user-uploaded pictures.

A full first installation writes the custom 8 MB partition table. A normal
firmware update preserves NVS configuration and the existing user gallery.

## First startup and fallback hotspot

On first startup the station creates:

```text
SSID: Epaper-Setup-XXXXXX
Setup Wi-Fi password: generated per device
Web username: admin
Web password: a different generated password
Management URL: http://192.168.4.1/
```

Both passwords and QR codes are shown on the e-paper setup page. The setup
Wi-Fi password is used to join the hotspot. The separate web password is used
for administrator access in the browser.

After the station joins home Wi-Fi, the fallback AP closes and the dashboard
continues running on the home LAN:

```text
http://weather-station-xxxxxx.local/
http://STATION_IP/
```

The current IP and hostname are shown on the information page. If the home
network cannot be reached, the station automatically starts the fallback AP.
A 2.5-second rotary hold unlocks sensitive settings for 10 minutes on a working LAN. If the station is offline, the same action opens the fallback AP for recovery.

## Phone dashboard

The embedded responsive interface has four sections:

- **Dashboard:** current weather, forecast, local and remote sensors, data age,
  node diagnostics, station mode, IP and last error.
- **Settings:** home Wi-Fi, location, timezone, refresh intervals, boot mode,
  separate fallback and administrator passwords, and up to eight remote nodes.
- **Gallery:** preview, crop, convert, upload, delete and restore pictures.
- **Project:** firmware version, device ID, project links and QR codes.

The read-only dashboard is available on the trusted LAN without entering the
administrator password. Display controls require the separate web password.
Network and node configuration changes additionally require a 2.5-second
physical rotary hold, which opens a ten-minute settings window.

## Buttons and operating modes

| Control | Action |
| --- | --- |
| MENU, GPIO2 | Switch to weather and immediately refresh all data |
| EXIT, GPIO1 | Open gallery, then advance one image per press |
| Rotary short click, GPIO5 | Toggle station information page |
| Rotary hold 2.5 s, GPIO5 | Unlock settings for 10 minutes; open fallback AP if offline |
| Rotary previous/next, GPIO6/GPIO4 | Change image or remote-sensor page |
| Restart | Weather by default, or gallery if configured |

The gallery works without home Wi-Fi, Internet access or a mounted LittleFS
partition. Ten default images are part of the application binary.

## Independent refresh schedules

The visible e-paper mode and data collection are separate.

Default intervals:

- Internet weather and air quality: 60 minutes
- Local and remote sensors: 15 minutes
- Gallery image rotation: 30 minutes

When the e-paper is in gallery mode, the station still updates weather and
sensors on schedule. The screen remains in gallery mode, while the phone
Dashboard receives the new values. A manual Dashboard refresh also updates the
data without switching the e-paper back to weather.

The station uses Open-Meteo for current weather, forecast, precipitation
probability and air quality. No Open-Meteo API key is required for eligible use
under the provider's current terms. Pressure shown on the display comes from
the online service, not from a physical barometer.

## Pairing ESP32-C3 sensor nodes

The same firmware is used for a greenhouse, garage, garden or other location.
A node never opens its own setup hotspot. It is configured over physical USB
from the public project website.

Recommended workflow:

1. Flash the ESP32-C3 installer in desktop Chrome or Edge.
2. In the Sensor Node Setup form enter its name, sensor labels and home Wi-Fi.
3. Keep `DHCP + .local` unless the network specifically requires static IPv4.
4. Click **Configure and download pairing profile**.
5. The node confirms that configuration was saved to NVS and restarts.
6. Click **Verify node over USB** to see connection, IP and sensor status.
7. Import the downloaded `.node.json` file in the station Settings tab.
8. Save station settings and check the node diagnostic state on the Dashboard.

The profile contains the node ID, hostname, labels and a randomly generated
256-bit pairing secret. It never contains the home Wi-Fi password.

Each node normally appears under a unique name such as:

```text
weather-node-a1b2c3.local
```

DHCP reservation in the router is optional. Static IPv4 is available in the
advanced node form, but is not required for normal operation.

## Node communication and diagnostics

The station resolves the node's `.local` hostname, signs each request with
HMAC-SHA256 and calls:

```text
GET http://NODE_HOST/api/v1/readings
```

The secret itself is not sent over Wi-Fi. Endpoints are read-only and there is
no remote node-configuration route.

Each ESP32-C3 samples its sensors in the background, retries an unavailable
DHT11 up to four times with 2.2-second spacing, and keeps the latest sample in
memory. The station receives that cached result immediately. Dashboard states
distinguish common failures such as unresolved hostname, unreachable node,
authentication failure, invalid response and missing sensor data.

A guest Wi-Fi network may block communication between clients. Use a trusted
home or IoT network that allows the phone, station and nodes to reach each
other. Do not expose station or node HTTP ports to the Internet.

## Adding custom gallery pictures

The local Gallery tab accepts:

- JPG and JPEG
- PNG
- WebP
- maximum source file size: 25 MB
- any source dimensions or orientation

The browser automatically:

1. reads EXIF orientation when supported,
2. centre-crops to the 792:272 aspect ratio,
3. resizes to exactly 792 x 272,
4. applies thresholding or Floyd-Steinberg dithering,
5. shows a preview,
6. uploads only the fixed 26,936-byte one-bit EPD file.

The original photo is not uploaded to an Internet service. Very large source
dimensions are reduced automatically, but files larger than 25 MB are rejected
to avoid excessive memory use on a phone.

## Default gallery and image rights

The build downloads ten selected Unsplash photographs, converts them to
high-contrast one-bit 792 x 272 frames and embeds them in the station. Credits
and usage terms are listed in [PHOTO_CREDITS.md](PHOTO_CREDITS.md).

## Security and HTTPS

The management service is intended for a trusted local WPA2/WPA3 network only.
Administrative operations require a separate password, same-origin checks and
a custom write header. Sensitive network and node changes also require a
ten-minute physical settings window. Sensor requests use per-node HMAC secrets.

The default local service uses HTTP. A generic self-signed certificate bundled
in a public repository would not provide trusted device identity and would
produce browser warnings. Advanced users can place the device behind a trusted
local reverse proxy or their own local certificate authority. See
[SECURITY.md](SECURITY.md) for the threat model and deployment guidance.

## License and provenance

The station source is GPL-3.0-only because it links to GxEPD2. The standalone
ESP32-C3 node source is MIT licensed in `firmware/sensor-node/LICENSE`. Photos
retain their upstream usage terms.

The firmware is an independent implementation for the documented hardware
pinout. It does not redistribute Elecrow example source files, demo bitmaps,
icons or fonts. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
