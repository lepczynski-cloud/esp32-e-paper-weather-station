# Main station firmware

PlatformIO project for the Elecrow CrowPanel ESP32-S3 5.79-inch black-and-white
e-paper display, 792 x 272. Current version: **4.10.0**.

## Build and upload

```sh
pio run -d firmware/station
pio run -d firmware/station -t upload
```

The pre-build script embeds the local management portal and ten default 1-bit
gallery frames in the application. LittleFS stores user-added images.

## Wiring and controls

| Pin / control | Function |
| --- | --- |
| GPIO8 | Optional local DHT11 DATA |
| 3V3 / GND | DHT11 power |
| MENU, GPIO2 | Weather mode and immediate refresh |
| EXIT, GPIO1 | Gallery mode and next image |
| MENU + EXIT, 3 s | Confirm a waiting browser unlock request |
| Rotary click, GPIO5 | Information page |
| GPIO6 / GPIO4 | Previous / next image or sensor page |

Weather and sensor schedules keep running while the gallery is displayed.

## Network access

After first setup, the dashboard is available through the station IP and:

```text
http://weather-station-xxxxxx.local/
```

The fallback hotspot is used only for initial setup or when configured home
Wi-Fi cannot be reached.

## Remote sensor polling

The station controls how often remote sensors are requested. The default is 15
minutes and can be changed in the local Settings page.

For every due refresh, the station:

1. resolves the node hostname or uses its last known IP,
2. sends an HMAC-authenticated request,
3. waits up to 18 seconds for the node to complete its DHT11 attempts,
4. retries transient network errors up to three times,
5. requests one additional sample when the node replies correctly but has no
   valid data from either sensor.

The ESP32-C3 node does not continuously poll its sensors. It performs the
physical DHT11 read only when this station asks for data. Immediate duplicate
requests use a short cache, matching the behaviour of the earlier stable node
implementation.

A valid last-good reading can remain visible for up to two hours. The dashboard
shows its age, while the e-paper keeps the clean temperature and humidity
layout.
