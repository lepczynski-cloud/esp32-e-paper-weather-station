# ESP32-S3 CrowPanel 5.79-inch e-paper station

Firmware version **4.7.0** targets the Elecrow CrowPanel ESP32-S3 5.79-inch
black-and-white 792 x 272 e-paper board. It combines Open-Meteo data, a local
DHT11 on GPIO8, paired ESP32-C3 sensor nodes, an offline gallery and a
mobile-friendly management dashboard.

## Build

From the repository root:

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
python3 scripts/embed_station_assets.py
pio run -d firmware/station
pio run -d firmware/station -t upload
```

The pre-build hook embeds `portal.html` and ten generated EPD frames in the
application. LittleFS is used only for user-uploaded pictures.

## First setup and recovery

A fresh installation creates a temporary fallback hotspot and shows these
values on the e-paper screen:

```text
SETUP SSID: Epaper-Setup-XXXXXX
SETUP PIN:  eight-digit per-device PIN
WEB USER:   admin
WEB PASS:   admin
```

The setup PIN and WEB PASS are different credentials. Join the temporary Wi-Fi
with the setup PIN, then sign in to the local page with user `admin` and the
initial password `admin`. The portal requires a new administrator password
before normal settings are saved.

If the administrator password is forgotten, hold **MENU and EXIT together for
three seconds**. The Settings page can then request a temporary in-memory
physical token for ten minutes. This permits setting a new password without a
factory reset. The token disappears after the window closes or the station
restarts.

A firmware-only update preserves credentials already stored in NVS. Therefore,
an update from an older release does not silently replace an existing password
with `admin`.

## Network behaviour

- The management server remains available on the home LAN by IP and by the
  unique `weather-station-xxxxxx.local` hostname.
- The station keeps Wi-Fi connected with modem sleep.
- The fallback AP starts only on first setup or when home Wi-Fi cannot be
  reached.
- On a working LAN, holding MENU and EXIT together for three seconds unlocks
  sensitive settings for ten minutes without creating another access point.
- Background weather and sensor refresh continues in gallery and information
  modes without changing the visible e-paper mode.

## Controls

| Control | GPIO | Action |
| --- | ---: | --- |
| MENU | 2 | Weather mode and immediate weather/sensor refresh |
| EXIT | 1 | Gallery mode and next picture |
| MENU + EXIT, hold 3 s | 2 + 1 | Physical administration and password recovery |
| Rotary click | 5 | Information page |
| Rotary previous / next | 6 / 4 | Picture or sensor-page navigation |

## Remote nodes

The station and every node must join the same local 2.4 GHz Wi-Fi or IoT LAN.
Client/AP isolation must be disabled. A typical isolated guest network prevents
node discovery and sensor reads even when every device has Internet access.


Import the `.node.json` profile downloaded by the website USB configurator.
The profile provides the node ID, `.local` hostname, labels and HMAC secret.
The station never needs the node's home Wi-Fi password.

The USB configurator waits for the ESP32-C3 application to start, retries the
serial command, confirms the NVS write and then downloads the pairing profile.
A separate manual download button remains available in the same browser tab.
Use **Verify node over USB** if the board saved its settings but the original
acknowledgement was lost.

Configured sensors remain visible. Missing measurements show a crossed sensor
symbol and `--`. The Dashboard additionally reports states such as unresolved
hostname, unreachable node, authentication failure or unavailable DHT11.

## Custom images

The Gallery tab accepts JPG/JPEG, PNG and WebP files up to 25 MB. The browser
centre-crops and resizes any source dimensions to 792 x 272, converts to a
one-bit EPD file and displays a preview before upload.

See the repository root README for hardware wiring, pairing, security and full
build details.
