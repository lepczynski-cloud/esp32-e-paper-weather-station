# ESP32-S3 CrowPanel 5.79-inch e-paper weather station

Target: Elecrow CrowPanel ESP32-S3 (8 MB flash and 8 MB PSRAM), 792×272 black
and white e-paper, GxEPD2 GDEY0579T93 driver. Local DHT11 on GPIO8. Hardware
pins are defined in `include/board_pins.h` and summarized in the root README.

Open `platformio.ini` in CLion, run `pio run -t upload`, then install the
LittleFS gallery and local web settings page with `pio run -t uploadfs`. The
gallery photo files are generated from credited, free-use sources by:

```
python3 -m pip install Pillow==11.3.0
python3 ../../scripts/prepare_gallery.py
```

Run from the repository root for the normal relative paths, or use
`bash scripts/build_pages.sh` to build the website and both firmwares.

On first boot, the station shows `Epaper-Setup-XXXXXX` and a unique WPA2
password for a temporary setup AP. Log into http://192.168.4.1 as `admin`.
After provisioning, the AP is disabled. **Hold the rotary switch for 2.5 s**
to reopen the AP for 10 minutes. **Short click** instead shows the device
information page: project link, last IP, SSID, region, refresh intervals and
sensor count (no stored credentials). MENU immediately refreshes weather and
sensor data; EXIT enters/advances photo gallery. Rotate to browse sensor pages
or gallery images.

The main portal can add up to eight remote nodes, specifying the **expected
static IP, API user/password and two label names**. Actual C3 network settings
are flashed over USB from the public project website, not remotely over
plaintext HTTP. Offline nodes' rows remain displayed with a missing-reading
icon and no false value. Up to three HTTP attempts per node and four DHT11
read attempts are used.

Default updates: weather and sensors 60 min, photos 30 min. Wi-Fi powers off
between weather refreshes unless explicitly configured otherwise. Last good
weather data is cached in NVS; local pressure is taken from Open-Meteo (not a
physical sensor). Weather uses HTTPS and no API key for eligible personal use.

See the root README for all wiring, security notes and photo licensing.
The station source code is GPL-3.0-only because the GxEPD2 driver is GPLv3.
