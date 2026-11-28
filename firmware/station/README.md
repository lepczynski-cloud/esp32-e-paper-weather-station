# ESP32-S3 CrowPanel 5.79-inch e-paper station

Firmware version **4.4.0** targets the Elecrow CrowPanel ESP32-S3 5.79-inch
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

## Network behaviour

- The management server remains available on the home LAN by IP and by the
  unique `weather-station-xxxxxx.local` hostname.
- The station keeps Wi-Fi connected with modem sleep.
- The fallback AP starts only on first setup or when home Wi-Fi cannot be reached.
- On a working LAN, a 2.5-second rotary hold unlocks sensitive settings for ten
  minutes without creating another access point.
- Background weather and sensor refresh continues in gallery and information
  modes without changing the visible e-paper mode.

## Controls

| Control | GPIO | Action |
| --- | ---: | --- |
| MENU | 2 | Weather mode and immediate weather/sensor refresh |
| EXIT | 1 | Gallery mode and next picture |
| Rotary click | 5 | Information page |
| Rotary hold | 5 | Unlock settings; fallback AP only when offline |
| Rotary previous / next | 6 / 4 | Picture or sensor-page navigation |

## Remote nodes

Import the `.node.json` profile downloaded by the website USB configurator.
The profile provides the node ID, `.local` hostname, labels and HMAC secret.
The station never needs the node's home Wi-Fi password.

Configured sensors remain visible. Missing measurements show a crossed sensor
symbol and `--`. The Dashboard additionally reports states such as unresolved
hostname, unreachable node, authentication failure or unavailable DHT11.

## Custom images

The Gallery tab accepts JPG/JPEG, PNG and WebP files up to 25 MB. The browser
centre-crops and resizes any source dimensions to 792 x 272, converts to a
one-bit EPD file and displays a preview before upload.

See the repository root README for hardware wiring, pairing, security and full
build details.
