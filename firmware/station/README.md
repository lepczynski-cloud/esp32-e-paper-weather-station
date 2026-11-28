# ESP32-S3 CrowPanel 5.79-inch e-paper station

Firmware version **4.3.0** targets the Elecrow CrowPanel ESP32-S3 5.79-inch
black-and-white 792 × 272 e-paper board. It uses GxEPD2's GDEY0579T93 driver,
a local DHT11 on GPIO8, Internet weather data, multiple ESP32-C3 sensor nodes,
a full-screen gallery and a temporary local management portal.

## Build

From the repository root:

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
python3 scripts/embed_station_assets.py
pio run -d firmware/station
pio run -d firmware/station -t upload
```

The PlatformIO pre-build hook embeds `portal.html` and the ten generated EPD
frames into the application. This makes first-run setup and the built-in
gallery independent of LittleFS. The custom filesystem is mounted explicitly
using its `littlefs` partition label and remains available for user-uploaded
images.

## Controls

| Control | GPIO | Action |
| --- | ---: | --- |
| MENU | 2 | Weather mode and immediate weather/sensor refresh |
| EXIT | 1 | Gallery mode and next picture |
| Rotary click | 5 | Information page |
| Rotary hold | 5 | Temporary setup AP for 10 minutes |
| Rotary previous / next | 6 / 4 | Picture or sensor-page navigation |

Controls work during first-run setup. Gallery mode does not require the home
network or Internet.

## Setup credentials

First boot generates two different secrets:

- setup AP WPA2 password,
- local web administrator password.

Both are displayed with SSID, username and panel URL on the setup screen. The
portal is served from `http://192.168.4.1/`. QR codes for the panel and project
website appear on setup and information pages, never on the main weather page.

The responsive portal exposes Dashboard, Settings, Gallery and Project tabs.
It can display current readings, refresh data and control the visible mode from
a phone. The portal closes after 10 minutes once the station has been
configured.

## Data availability

The station performs up to four local DHT11 attempts and up to three HTTP
attempts per remote node. Every configured remote sensor retains its label on
the e-paper. Missing data is represented by a crossed sensor icon and `--`.
No `LIVE` or cache-status labels are rendered.

See the repository root README for wiring, network architecture, gallery
credits, security and local build details.
