# Main station firmware

PlatformIO project for the Elecrow CrowPanel ESP32-S3 5.79-inch black-and-white
e-paper display, 792 x 272. Current version: **4.9.0**.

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

## Remote node behaviour in 4.9

The station accepts a node measurement when it is valid and no older than two
hours. A failed latest DHT11 cycle therefore does not immediately blank a recent
last-good value. The dashboard identifies it as `LAST GOOD READING` and shows
its age.

Node hostnames are resolved with mDNS/DNS. The last successful IP is retained in
RAM as a fallback for temporary multicast-resolution failures.

Update the ESP32-C3 firmware as well, because 4.9 also restarts the node HTTP
server and mDNS responder after Wi-Fi reconnects.
