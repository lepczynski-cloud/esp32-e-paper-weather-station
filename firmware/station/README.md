# Main station firmware

PlatformIO project for the Elecrow CrowPanel ESP32-S3 5.79-inch black-and-white
e-paper display, 792 x 272. Current version: **4.8.0**.

## Build and upload

```sh
pio run -d firmware/station
pio run -d firmware/station -t upload
```

The pre-build script embeds the local management portal and ten default 1-bit
gallery frames in the application. LittleFS is used only for user-added images
and seeded copies of the defaults.

## Wiring

| Pin | Function |
| --- | --- |
| GPIO8 | Optional local DHT11 DATA |
| 3V3 / GND | DHT11 power |
| GPIO2 | MENU |
| GPIO1 | EXIT |
| GPIO5 | Rotary click |
| GPIO6 / GPIO4 | Rotary previous / next |

The supported e-paper pin mapping is in `include/board_pins.h`.

## First setup and LAN access

After a clean installation the station opens `Epaper-Setup-XXXXXX` and shows its
setup PIN, `admin` / `admin` web credentials and `http://192.168.4.1/` on the
display. After joining home Wi-Fi, the dashboard remains available by station
IP and `weather-station-xxxxxx.local`.

## Administration

The preferred method is physical confirmation:

1. Tap **Start physical unlock** in the Settings page.
2. Hold MENU + EXIT for three seconds.
3. The requesting browser tab receives a temporary ten-minute token.

A custom WEB PASS is optional. Physical unlock permits setting a new password
without entering the old one.

## Update behavior

The browser installer always writes the bootloader, partition table and
application. Leave **Erase device** unchecked to preserve NVS configuration and
custom LittleFS pictures. Select it only for a clean reset. Default wallpapers
are embedded in the application and are restored or migrated on boot.

## Operating controls

| Control | Action |
| --- | --- |
| MENU | Weather mode and immediate data refresh |
| EXIT | Gallery mode and next image |
| MENU + EXIT, 3 s | Confirm a waiting browser unlock request |
| Rotary click | Information page |
| Rotary directions | Gallery image or sensor page |

Weather and sensor schedules keep running while the gallery is displayed.
