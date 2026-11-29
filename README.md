# ESP32 E-Paper Weather Station

Open-source firmware for the **Elecrow CrowPanel ESP32-S3 5.79-inch
black-and-white e-paper display (792 x 272)** and reusable **ESP32-C3 Super
Mini** sensor nodes. The station combines Internet weather data, a local DHT11,
up to eight dual-sensor remote nodes and an offline picture gallery.

- Project website and USB installers: <https://weather-station.lepczynski.it/>
- Repository: <https://github.com/lepczynski-cloud/esp32-e-paper-weather-station>
- Current version: **4.8.0**

## Features

- Current weather, forecast, precipitation probability, pressure and air quality
  from Open-Meteo
- Local DHT11 plus up to 16 remote DHT11 readings from eight ESP32-C3 nodes
- Responsive LAN dashboard available by IP and a unique `.local` hostname
- Background weather and sensor refresh in both weather and gallery modes
- Ten offline 1-bit gallery images embedded in station firmware
- User image upload from a phone, with automatic crop and conversion to 792 x 272
- Temporary fallback hotspot for first setup or failed home Wi-Fi
- Physical administration unlock using MENU + EXIT
- HMAC-SHA256 authenticated station-to-node requests
- One browser installer per device, with an optional **Erase device** checkbox

## Repository layout

```text
firmware/station/       ESP32-S3 station firmware
firmware/sensor-node/   Generic ESP32-C3 dual-sensor node
web/                    Static project site, installers and USB configurator
assets/                 Default gallery source inventory
scripts/                Build, validation and packaging tools
```

Open each firmware directory as a separate PlatformIO project in CLion.

## Hardware and wiring

### Main station

| CrowPanel ESP32-S3 | Function |
| --- | --- |
| GPIO8 | Local DHT11 DATA |
| 3V3 / GND | Local DHT11 power |
| GPIO2 | MENU: weather and immediate refresh |
| GPIO1 | EXIT: gallery and next image |
| GPIO5 | Rotary click: information page |
| GPIO6 / GPIO4 | Rotary previous / next |

The e-paper connections and power-control pin are defined in
`firmware/station/include/board_pins.h` for the supported CrowPanel model.

### ESP32-C3 sensor node

| ESP32-C3 Super Mini | DHT11 #1 | DHT11 #2 |
| --- | --- | --- |
| 3V3 | VCC | VCC |
| GND | GND | GND |
| GPIO4 | DATA | not connected |
| GPIO5 | not connected | DATA |

A bare four-pin DHT11 needs a separate 4.7-10 kOhm pull-up resistor from DATA
to 3V3. Most three-pin breakout boards already include this resistor. Never
join the two DATA lines. Protect an outdoor DHT11 from direct sun, rain and
condensation while keeping airflow around it.

## Install or update from the website

The website shows one installer for the station and one for the sensor node.
The confirmation dialog contains an **Erase device** checkbox.

- Leave **Erase device unchecked** to update bootloader, partition table and
  firmware while preserving station NVS settings and user-added gallery images.
- Select **Erase device** for a clean installation or complete reset.

The ten default wallpapers are embedded in the station application, so they are
available after either path. A normal update also migrates the built-in gallery
while preserving user-created images.

After an update, wait for the board to restart. If a browser still shows an old
version, reload the project page without cache before installing again.

## First station setup

A new or erased station creates a temporary hotspot and shows these values on
the e-paper display:

```text
SSID: Epaper-Setup-XXXXXX
SETUP PIN: per-device eight-digit PIN
WEB USER: admin
WEB PASS: admin
URL: http://192.168.4.1/
```

The setup PIN joins the temporary Wi-Fi network. `admin` / `admin` opens the
first configuration page. Setting a custom WEB PASS is optional.

After the station joins home Wi-Fi, the fallback AP closes and the dashboard
remains available on the local network:

```text
http://weather-station-xxxxxx.local/
http://STATION_IP/
```

The fallback hotspot starts again only when the configured Wi-Fi cannot be
reached or during recovery.

## Physical administration unlock

Physical confirmation is the normal administration method:

1. Open the station dashboard and select **Settings**.
2. Tap **Start physical unlock**.
3. The browser waits and displays an instruction.
4. Hold **MENU + EXIT** on the station for three seconds.
5. The current browser tab receives a temporary token valid for ten minutes.

Clicking the web button alone never unlocks the station. The physical token is
kept only in RAM and disappears after timeout or restart.

After physical unlock, a forgotten WEB PASS can be replaced without entering
the old one. A custom WEB PASS is optional and can be used as a remote
alternative within the trusted LAN.

## Add an ESP32-C3 node

The public website provides a USB setup form for node name, sensor labels,
Wi-Fi and optional static IPv4. The recommended default is DHCP plus a unique
`.local` hostname.

1. Install or update the sensor-node firmware.
2. Open the node configurator in desktop Chrome or Edge.
3. Write settings over USB and verify the node.
4. Download the generated `.node.json` pairing profile.
5. Open the station Settings page and import the profile.
6. Use physical unlock and save the station configuration.

The station, node and management phone/computer must use the **same reachable
2.4 GHz LAN or IoT network**. Guest/client/AP isolation must be disabled.
The pairing profile contains the node secret but never the Wi-Fi password.

## Gallery

The built-in gallery works without Internet access, home Wi-Fi or LittleFS.
User images are stored in LittleFS and can be managed from the phone dashboard.
Supported source formats are JPG/JPEG, PNG and WebP up to 25 MB. The browser
centre-crops, resizes and converts every image to a 792 x 272, 1-bit frame before
uploading it to the station.

The default set contains nine Unsplash-licensed photographs and one public-
domain Library of Congress photograph. See `PHOTO_CREDITS.md` for sources and
terms.

## Local build

Requirements: Python 3.13, PlatformIO and Pillow.

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
python3 scripts/embed_station_assets.py

pio run -d firmware/station
pio run -d firmware/station -t upload

pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

To build the complete static website and both browser installers:

```sh
bash scripts/build_pages.sh
```

The output is written to `dist/` and is intentionally not committed.

## Security

Keep the station and nodes on a trusted local network. Do not expose their HTTP
ports through port forwarding or a public tunnel. Node reads are authenticated
with a separate HMAC secret per device. The dashboard is readable on the LAN,
while settings require a custom WEB PASS or fresh physical confirmation.

More detail is available in `SECURITY.md`.

## Licenses

- Main station and repository content: GPL-3.0-only
- Standalone ESP32-C3 sensor-node source: MIT
- Third-party libraries and media retain their own terms

See `THIRD_PARTY_NOTICES.md` and `PHOTO_CREDITS.md`.
