# ESP32 E-Paper Weather Station

Independent open-source firmware for the **Elecrow CrowPanel ESP32-S3
5.79-inch black-and-white e-paper display, 792 x 272**, together with reusable
ESP32-C3 Super Mini sensor nodes. The station combines Internet weather data,
a local DHT11, up to eight dual-sensor remote nodes and an offline monochrome
picture gallery.

**Project website and USB installers:** https://weather-station.lepczynski.it/  
**Repository:** https://github.com/lepczynski-cloud/esp32-e-paper-weather-station

Current source version: **4.7.0**

## What version 4.7 changes

- The LAN dashboard now uses real inline weather icons instead of the words
  `SUN`, `CLOUD`, `RAIN`, and similar labels. The physical e-paper already used
  geometric weather icons; this release brings the browser view in line with it.
- Dashboard typography is larger and responsive. On phones the weather, sensor
  and forecast sections stack vertically rather than shrinking the 792 x 272
  layout until the numbers become unreadable.
- Temperature and humidity are rendered as separate values with a visible gap
  and divider, so browser whitespace collapsing can no longer join them.
- USB provisioning and both READMEs now state the key network requirement:
  station, node and management phone/computer must use the same local 2.4 GHz
  LAN for discovery and access, with client/AP isolation disabled. USB flashing
  itself remains local and does not require network access.
- USB node status now reports the configured SSID, allowing the provisioner to
  show which LAN the node attempted to join and a specific warning when it has
  not connected.

## What version 4.6 changed

- The browser configurator no longer changes DTR or RTS after opening an
  ESP32-C3 serial port. On native USB Serial/JTAG those signals can control
  reset and boot mode, so toggling them could leave a correctly flashed board
  in the ROM downloader instead of the weather-node application.
- Sensor-node firmware now accepts provisioning commands through both native
  USB CDC and UART0. This supports common ESP32-C3 Super Mini variants as well
  as compatible boards that place a USB-to-UART bridge behind the USB socket.
- USB timeout messages include recent serial output and recognise the ROM
  download-mode message, making it clear when RESET must be pressed without
  holding BOOT. Configuration frames are sent in small chunks and both receive
  buffers are enlarged to avoid losing longer Wi-Fi and pairing settings.
- The website architecture graphic now uses one centred vertical connector and
  one horizontal branch rather than three misleading vertical lines.
- ESP32-C3 USB setup now waits for an explicit firmware handshake and retries
  commands after native USB restarts. A delayed boot no longer immediately
  becomes a generic timeout.
- The node pairing profile is downloaded automatically after a confirmed NVS
  write and can also be downloaded again manually from the same browser tab.
  A successful USB verification can recreate the profile after a lost
  acknowledgement, using the values still present in the form.
- ESP Web Tools manifests keep the product name and firmware version separate,
  so the confirmation dialog no longer prints the version twice.
- Fresh station installations use a per-device eight-digit fallback-AP PIN and
  the documented initial web password `admin`. The panel requires that default
  password to be replaced before normal settings are saved.
- Holding **MENU and EXIT together for three seconds** opens a ten-minute
  physical administration window. The phone can request a temporary in-memory
  token during that window, so a forgotten web password can be replaced without
  erasing the station or exposing a permanent bypass.
- Existing v4.4 credentials are preserved by firmware-only updates. The
  physical recovery flow works even when the previous generated password was
  not written down.
- The phone dashboard stays available on the home LAN by station IP and its
  unique `weather-station-xxxxxx.local` hostname. The fallback hotspot is only
  for initial setup or connection recovery.
- Weather and sensor schedules keep running in weather, gallery and information
  modes. Background updates never force the e-paper out of gallery mode.
- ESP32-C3 nodes use DHCP and unique `.local` hostnames by default, with optional
  static IPv4, background DHT11 sampling and HMAC-SHA256 authenticated reads.
- The image tool accepts JPG/JPEG, PNG and WebP files up to 25 MB, applies
  orientation, centre-crops and resizes them to 792 x 272 in the browser.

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
| GPIO5 | Rotary click, station information page |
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

On a fresh first startup the station creates:

```text
SSID: Epaper-Setup-XXXXXX
Setup Wi-Fi PIN: an eight-digit per-device code
Web username: admin
Initial WEB PASS: admin
Management URL: http://192.168.4.1/
```

The setup PIN, initial web credentials and QR codes are shown on the e-paper
setup page. The PIN is used only to join the temporary hotspot. The initial
`admin` web password is intentionally easy to recover during first setup, but
sensitive changes still require physical confirmation and the panel requires a
new password of at least eight characters before saving normal settings.

After the station joins home Wi-Fi, the fallback AP closes and the dashboard
continues running on the home LAN:

```text
http://weather-station-xxxxxx.local/
http://STATION_IP/
```

The current IP and hostname are shown on the information page. If the home
network cannot be reached, the station automatically starts the fallback AP.
On a working LAN, hold MENU and EXIT together for three seconds to open a
ten-minute physical administration window. In the phone panel choose **Use
physical unlock** to obtain a temporary browser-session token. This is also the
password-recovery method.

## Phone dashboard

The embedded responsive interface has four sections:

- **Dashboard:** current weather, forecast, local and remote sensors, data age,
  node diagnostics, station mode, IP and last error.
- **Settings:** home Wi-Fi, location, timezone, refresh intervals, boot mode,
  separate fallback and administrator passwords, and up to eight remote nodes.
- **Gallery:** preview, crop, convert, upload, delete and restore pictures.
- **Project:** firmware version, device ID, project links and QR codes.

The read-only dashboard is available on the trusted LAN without entering the
administrator password. Display controls and gallery writes require either the
changed web password or a current physical-session token. Network and node
configuration changes always require the ten-minute physical window opened by
holding MENU and EXIT together for three seconds.

## Buttons and operating modes

| Control | Action |
| --- | --- |
| MENU, GPIO2 | Switch to weather and immediately refresh all data |
| EXIT, GPIO1 | Open gallery, then advance one image per press |
| MENU + EXIT, hold 3 s | Open the physical administration/recovery window for 10 minutes |
| Rotary short click, GPIO5 | Toggle station information page |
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

**Network requirement:** the main station and every node must join the same
local 2.4 GHz Wi-Fi or IoT network. Client/AP isolation must be disabled. The
computer can flash and configure a node over USB from any network, but the
station cannot discover or read it until both devices share the same LAN. A
phone or computer opening the local dashboard must also be on that LAN.

Recommended workflow:

1. Flash the ESP32-C3 installer in desktop Chrome or Edge.
2. In the Sensor Node Setup form enter its name, sensor labels and home Wi-Fi.
3. Keep `DHCP + .local` unless the network specifically requires static IPv4.
4. Click **Write settings and download pairing profile**. The browser first
   waits for a `hello`/`ready` reply from the firmware without toggling DTR/RTS,
   then retries the authorised matching port before sending credentials.
5. The node confirms that configuration was saved to NVS and restarts. The
   browser starts the `.node.json` download and enables **Download pairing
   profile again** for browsers that block the automatic download.
6. Click **Verify node over USB** to see connection, IP and sensor status. If
   the original acknowledgement was lost but NVS was written, verification can
   recreate the manual profile while the original form values remain open. A
   short SHA-256 fingerprint is compared first so the browser cannot recreate a
   profile with a secret belonging to another node.
7. Import the `.node.json` file in the station Settings tab.
8. Hold MENU and EXIT for three seconds, use physical unlock or the changed web
   password, save station settings, and check the node state on the Dashboard.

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
