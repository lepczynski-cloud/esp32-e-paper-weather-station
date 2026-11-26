# ESP32 E-Paper Weather Station

Independent, open-source firmware for the **Elecrow CrowPanel ESP32-S3 5.79-inch
black-and-white e-paper (792 × 272)** plus reusable ESP32-C3 Super Mini sensor
nodes. The station shows current weather, forecast and air quality from
Open-Meteo, alongside a wired DHT11 and up to **eight remote nodes / sixteen
remote DHT11 readings**. It also has a full-screen monochrome photo gallery.

**Website & USB installers:** https://weather-station.lepczynski.it/  
**Repository:** https://github.com/lepczynski-cloud/esp32-e-paper-weather-station

> Status: v4.2 source package (C++11 sensor-entry build fix and Python 3.13.3). Cloudflare must first compile and publish the
> firmwares and images. Real ESP32 hardware flashing, browser installer and
> runtime behavior have not yet been validated on the physical boards.

## Repository layout

```text
firmware/station/       ESP32-S3, e-paper, local DHT11, API, photo gallery, local portal
firmware/sensor-node/   ESP32-C3, GPIO4/GPIO5 DHT11, static IPv4, USB serial setup
web/                    Public static project website, USB installer and USB node provisioner
assets/gallery_sources.json
                        Ten selected free-use photographic sources
scripts/prepare_gallery.py
                        Convert downloaded photos into high-contrast 1-bit images
scripts/build_pages.sh  Single Cloudflare Pages build pipeline for both firmwares + website
scripts/pack_firmware.py
                        Package firmware binaries and four ESP Web Tools manifests
scripts/validate_project.py
                        Offline project and generated-artifact validation
PHOTO_CREDITS.md        Authors, source links and rights for all ten photographs
THIRD_PARTY_NOTICES.md, SECURITY.md, LICENSE
```

There is **no GitHub Actions workflow**, `wrangler.jsonc`, deployment tokens or
Cloudflare configuration file in this repository. Connect the repository to
Cloudflare Pages and use `bash scripts/build_pages.sh` as the build command,
with `dist` as the output folder. Publishing, building and hosting are handled
by Cloudflare, while GitHub holds the source only.

The repository's `.python-version` selects **Python 3.13.3** for Cloudflare
Pages builds. No `PYTHON_VERSION` environment variable is required in the
Cloudflare dashboard. Use the **Pages build image v3**.

**v4.2 build fix:** The ESP32 compilation uses a C++11-compatible initializer
for configured sensor rows in `node_client.cpp` and explicit construction of
button definitions in `main.cpp`. This fixes the Cloudflare compiler errors
about assigning brace-enclosed initializer lists to `NodeClient::Entry`.


## Parts used and exact wiring

**Main unit:** Elecrow CrowPanel ESP32-S3 5.79-inch, resolution 792 × 272,
dual SSD1683 e-paper driver, 8 MB flash, 8 MB PSRAM, USB supply, plus one
external **DHT11 module**. The e-paper and buttons are integrated on the board.

| Main ESP32-S3 | Function |
| --- | --- |
| GPIO8 | DHT11 DATA |
| 3V3 / GND | DHT11 power and ground |
| GPIO12 / GPIO11 | E-paper SPI SCK / MOSI |
| GPIO45 / GPIO46 | E-paper CS / DC |
| GPIO47 / GPIO48 | E-paper reset / busy |
| GPIO7 | E-paper power switch |
| GPIO2 | MENU (weather) |
| GPIO1 | EXIT (photo gallery) |
| GPIO5 | Rotary click (info / long-hold AP) |
| GPIO4 / GPIO6 | Rotary direction inputs |

**Remote unit:** ESP32-C3 Super Mini with two DHT11 breakout modules and a
5 V USB power supply for the C3. Sensors use 3.3 V (not 5 V on GPIO data).

| ESP32-C3 | First DHT11 | Second DHT11 |
| --- | --- | --- |
| 3V3 | VCC | VCC |
| GND | GND | GND |
| GPIO4 | DATA | not connected |
| GPIO5 | not connected | DATA |

Bare 4-pin DHT11 devices need an individual 4.7–10 kΩ pull-up from each
DATA line to 3V3. Three-pin sensor modules usually already have the resistor.
Keep the outside sensor in a shaded, ventilated, rain-protected housing; a
DHT11 is not a waterproof professional weather probe. Sensor breakout LEDs can
optionally be desoldered or isolated to avoid constant illumination.

The two data GPIOs must **never be connected to each other**. Disconnect power
before changing wiring. See the [Elecrow hardware pin reference](https://www.elecrow.com/wiki/CrowPanel_ESP32_E-paper_5.79-inch_HMI_Display.html).

## Two firmware projects in one Git repository

Open `firmware/station/platformio.ini` or
`firmware/sensor-node/platformio.ini` separately in CLion/PlatformIO.

```sh
# Main e-paper station
pio run -d firmware/station
pio run -d firmware/station -t upload

# First build the downloaded photo gallery (internet needed)
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
pio run -d firmware/station -t uploadfs

# Generic dual-DHT11 ESP32-C3 (one firmware for any number of nodes)
pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

**IMPORTANT:** New station releases use a custom 8 MB flash partition table
and LittleFS. When migrating from v3, back up configuration and custom images,
then perform a full flash plus LittleFS upload, not an app-only update.

## Remote node setup: static IPv4 over USB, never AP

The **C3 does not enable a Wi-Fi setup hotspot**, and it does not request a
DHCP address. If it is not configured, it waits for a JSON configuration
command over its physical USB serial connection while Wi-Fi stays off.

1. Open the public website's **Node setup** section in desktop Chrome or Edge.
2. Fill in the node name (`Greenhouse`, `Garage`, etc.), the two sensor labels,
   Wi-Fi credentials, a **unique static IP**, gateway, subnet, DNS and API key.
   The form never transmits those credentials to the site server.
3. Connect the C3 via USB and flash the sensor-node firmware from the site's
   ESP Web Tools installer, or flash the same firmware with PlatformIO.
4. Close the flasher/Serial Monitor, reconnect or reset USB if needed, then
   click **Write settings via USB** on the website. Grant browser serial-port
   permission. The C3 validates the settings, saves NVS and restarts.
5. Add the **same IP, API user and password**, node name and two sensor labels
   to the main station's local web settings. Repeat with a different static IP
   for each additional C3.

Example, **only if your router uses the `192.168.100.0/24` network**:

| Node | Static address | Sensor labels |
| --- | --- | --- |
| Greenhouse | `192.168.100.60` | Inside / Outside |
| Garage | `192.168.100.61` | Room / Attic |
| Garden | `192.168.100.62` | North / South |

The gateway must match **your** router (e.g., `192.168.100.1`) and addresses
must be unused and ideally excluded from the router's DHCP lease range to
avoid conflicts. A static address must be within the same subnet as the
router. Duplicate addresses will cause network issues.

The node offers just two authenticated, read-only local endpoints:

```sh
curl -u station:YOUR_NODE_API_PASSWORD http://192.168.100.60/api/v1/health
curl -u station:YOUR_NODE_API_PASSWORD http://192.168.100.60/api/v1/readings
```

Each request triggers up to four DHT11 reads with 2.2-second retries. Results
are cached for 30 seconds to avoid repeated measurements during a brief HTTP
retry. The C3 remains connected to trusted 2.4 GHz Wi-Fi, with Wi-Fi modem
sleep enabled, waiting for the main station to request data. There is no MQTT
broker, cloud intermediary, or remote configuration API.

### Station local settings and access point

On the main station's **first startup**, an AP `Epaper-Setup-XXXXXX` opens with
an automatically generated password displayed on the e-paper screen. Connect
to the AP and open `http://192.168.4.1` with Basic Auth username `admin` and
the shown password. Configure Wi-Fi, location, timezone, refresh intervals,
remote-node IPs/labels/passwords and image gallery.

After setup, the AP is **off** by default. Hold the rotary button for about
**2.5 seconds** to open it again for **10 minutes**. A **short rotary click**
shows an information screen instead of starting an AP. The information page
shows project URL, last assigned IP, SSID, city, time zone, update intervals,
uptime and number of configured nodes, but does not show stored passwords.

The station portal configures which nodes to request and how to label them.
It intentionally **does not write Wi-Fi credentials or network settings to a
remote C3 over unencrypted HTTP**. Change a C3's actual static IP by connecting
its USB cable and running the site's USB provisioner again, then update the
corresponding station entry. This reduces exposure of credentials on the LAN.

## Buttons, screen and missing readings

| Control | Action |
| --- | --- |
| MENU / GPIO2 | Return to weather and immediately refresh weather + sensors |
| EXIT / GPIO1 | Enter gallery, then next picture on each subsequent press |
| Rotary short click / GPIO5 | Show/hide project + IP + configuration info page |
| Rotary hold 2.5 s / GPIO5 | Open local Wi-Fi configuration AP for ten minutes |
| Rotary left/right / GPIO4, GPIO6 | Cycle photos or pages of remote sensors |
| Restart | Weather mode by default (gallery boot is configurable) |

Sensor measurements are displayed in bordered rows distinct from the weather
forecast. **All enabled/configured sensor labels remain visible**, regardless
of connectivity. A failed reading displays a crossed-out sensor icon and `--`
where its value would appear, not a status label, an invented 0 °C, or an
outdated cached reading. The main station tries HTTP up to three times per
node; each C3 retries each DHT11 up to four times.

The main unit separately reads local GPIO8 DHT11 (up to four attempts), fetches
Open-Meteo current weather + up to eight forecast points + air quality, queries
all configured remote nodes and renders the e-paper. Default intervals are
**60 min weather**, **60 min sensors** and **30 min photo carousel**, all
editable. It can turn Wi-Fi off between updates, keeping the last valid online
weather in NVS if an API request fails. **Pressure is from the weather API**, not
a local barometer.

## Real photo gallery

Ten curated photographs from Unsplash (hacker, electric guitar, Colosseum,
cyberpunk Tokyo, Mount Fuji, Earth, cat, lighthouse, race cars and the Moon)
are **downloaded at Cloudflare build time**, not invented or copied from a
demo. They are auto-cropped, contrast enhanced and converted using
Floyd–Steinberg dithering to one-bit 792 × 272 `.epd` images, with matching
WebP previews. Credits and licensing are in [PHOTO_CREDITS.md](PHOTO_CREDITS.md).
They are **not CC0**. The source photographs are not committed to Git to keep
the repository small.

To create the same files locally (internet access required):

```sh
python3 -m pip install Pillow==11.3.0
python3 scripts/prepare_gallery.py
```

The station's local portal can also convert JPG/PNG/WebP to one bit and upload
or delete them (up to 30 images). Auto-advance defaults to every 30 minutes.

## License and security

The main station source is GPL-3.0-only because it uses GPLv3 GxEPD2. The
separate, non-linked C3 node source is MIT; check `firmware/sensor-node/LICENSE`.
Photos retain their original Unsplash License, and the website credits them.
The code is designed independently for known Elecrow hardware pinouts; it
contains no Elecrow demonstration firmware, bitmap, icon or font files.
Public repositories do not automatically grant permission to copy sample code.
See [SECURITY.md](SECURITY.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Keep these devices on a trusted WPA2/WPA3 local network. The node API uses
**HTTP Basic Auth without TLS**. Neither C3 nor station should be made
accessible through port forwarding, Cloudflare Tunnel or the public internet.
Open-Meteo's no-key free API has separate non-commercial conditions and data
attribution requirements. Check the service terms for your intended use.

**Build note:** Project structure, JavaScript and gallery conversion have been
checked statically, but full ESP32 PlatformIO compilation and on-device tests
have not been performed in the current environment. The first Cloudflare build
and first physical flash are the integration checkpoints.
