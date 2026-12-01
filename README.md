# ESP32 E-Paper Weather Station

Open-source firmware for the **Elecrow CrowPanel ESP32-S3 5.79-inch
black-and-white e-paper display (792 x 272)** and reusable **ESP32-C3 Super
Mini** sensor nodes.

The station combines Internet weather data, a local DHT11, up to eight remote
dual-sensor nodes and an offline picture gallery.

- Website and USB installers: <https://weather-station.lepczynski.it/>
- Repository: <https://github.com/lepczynski-cloud/esp32-e-paper-weather-station>
- Current version: **4.10.0**

## Main features

- Current weather, forecast, precipitation probability, pressure and air quality
  from Open-Meteo
- Local DHT11 plus up to 16 remote DHT11 readings from eight ESP32-C3 nodes
- Local phone dashboard available by IP and a unique `.local` hostname
- Weather and sensor refresh continues while the e-paper shows the gallery
- Ten offline 1-bit gallery images embedded in station firmware
- Phone image upload with automatic crop and conversion to 792 x 272
- Temporary fallback hotspot for first setup or failed home Wi-Fi
- Physical administration unlock using MENU + EXIT
- Per-node HMAC-SHA256 authentication

## Repository layout

```text
firmware/station/       ESP32-S3 station firmware
firmware/sensor-node/   Generic ESP32-C3 dual-DHT11 node
web/                    Static project site, installers and USB configurator
assets/                 Default gallery source inventory
scripts/                Build, validation and packaging tools
```

Open `firmware/station` and `firmware/sensor-node` as separate PlatformIO
projects in CLion.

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

### ESP32-C3 sensor node

| ESP32-C3 Super Mini | Function |
| --- | --- |
| GPIO4 | DHT11 sensor #1 DATA |
| GPIO5 | DHT11 sensor #2 DATA |
| 3V3 | Both sensor VCC pins |
| GND | Both sensor GND pins |

A bare four-pin DHT11 needs a separate 4.7-10 kOhm pull-up resistor from each
DATA line to 3V3. Most three-pin breakout boards already include the resistor.
Never join the two DATA lines.

Protect outdoor sensors from direct sun, rain and condensation while keeping
airflow around them.

## Install or update

The project website provides one installer for the station and one for the
sensor node. The ESP Web Tools dialog includes an **Erase device** checkbox.

- Leave **Erase device unchecked** to preserve Wi-Fi, station settings, paired
  nodes and user-added gallery images.
- Select **Erase device** only for a clean installation or complete reset.

Update both the station and all sensor nodes to **4.10.0**. This release
restores request-driven DHT11 measurements and increases the station timeout and
retry budget for the slower on-demand response.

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

After the station joins home Wi-Fi, the fallback AP closes and the dashboard
remains available on the local network:

```text
http://weather-station-xxxxxx.local/
http://STATION_IP/
```

## Administration

The preferred administration method is physical confirmation:

1. Open **Settings** in the station dashboard.
2. Select **Start physical unlock**.
3. Hold **MENU + EXIT** on the station for three seconds.
4. The current browser tab receives a temporary token valid for ten minutes.

A custom web password is optional. Physical unlock also permits replacing a
forgotten password without entering the old one.

## Add an ESP32-C3 node

1. Install the sensor-node firmware from the project website.
2. Close every Serial Monitor using the port.
3. Use **Sensor Node Setup** to write Wi-Fi, node name and sensor labels by USB.
4. Verify the node and download its `.node.json` pairing profile.
5. Import the profile in the station Settings page.
6. Physically unlock the station and save.

The station, node and management phone/computer must use the **same reachable
2.4 GHz LAN or IoT network**. Disable guest isolation, client isolation and AP
isolation. DHCP with the generated `.local` hostname is recommended. Static
IPv4 remains available as an advanced option.

The pairing profile contains a unique node secret but never the Wi-Fi password.

## Request-driven remote measurements

The ESP32-C3 nodes stay connected to the same local Wi-Fi as the station, but
they do not read DHT11 sensors continuously. The station controls the actual
measurement schedule through **Sensor refresh** in its local Settings page.

When a refresh is due:

1. the station sends one HMAC-authenticated request to each configured node,
2. the node reads both DHT11 sensors on demand,
3. each sensor gets up to four attempts with 2.2 seconds between attempts,
4. the node returns the result and waits for the next request.

The station waits up to 18 seconds for a response and retries transient network
failures up to three times. If the node responds correctly but neither DHT11
produces data, the station waits three seconds and requests one additional
sample. A short node-side cache prevents immediate duplicate requests from
repeating an already successful DHT transaction.

This design restores the simple request/response model used by the earlier
stable greenhouse implementation. It minimizes DHT activity and application
traffic while keeping the ESP32-C3 reachable through Wi-Fi modem sleep.

A failed new DHT11 attempt does not erase the last plausible value. The node
returns its age, and the station accepts it for up to two hours. The dashboard
shows `LAST GOOD READING`; the e-paper keeps the clean temperature/humidity
layout.

## Troubleshooting a node

Open the ESP32-C3 Serial Monitor at 115200 baud. Normal output includes:

```text
Wi-Fi connected: Home-IoT, IP 192.168.100.60
Sensor node ready: Greenhouse, weather-node-xxxxxx.local, IP ...
On-demand sample 12 complete: GPIO4=OK ...; GPIO5=OK ...
```

After a temporary network loss, expect:

```text
Wi-Fi disconnected; disconnect count 1
Retrying Wi-Fi connection and rebuilding services
Wi-Fi connected: ...
```

`LAST-GOOD` means the latest DHT11 attempt failed but a recent valid sample is
still available. Repeated `NO-DATA` indicates wiring, power, pull-up or sensor
problems.

## Gallery

The built-in gallery works without Internet access, home Wi-Fi or LittleFS.
User images are stored in LittleFS and can be managed from the phone dashboard.
Supported source formats are JPG/JPEG, PNG and WebP up to 25 MB. The browser
centre-crops, resizes and converts every image to a 792 x 272, 1-bit frame.

Photo sources and terms are listed in `PHOTO_CREDITS.md`.

## Local build

Requirements: Python 3.13, PlatformIO and Pillow.

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
python3 scripts/embed_station_assets.py

pio run -d firmware/station
pio run -d firmware/sensor-node
```

To build the static website and both browser installers:

```sh
bash scripts/build_pages.sh
```

The output is written to `dist/` and is intentionally not committed.

## Security

Keep the station and nodes on a trusted local network. Do not expose their HTTP
ports through port forwarding or a public tunnel. Node requests use a unique
HMAC secret per device. Dashboard viewing is local, while settings require a
password or fresh physical confirmation.

See `SECURITY.md` for details.

## Licenses

- Main station and repository content: GPL-3.0-only
- Standalone ESP32-C3 sensor-node source: MIT
- Third-party libraries and media retain their own terms

See `THIRD_PARTY_NOTICES.md` and `PHOTO_CREDITS.md`.
