# ESP32-C3 sensor node

Reusable PlatformIO firmware for an ESP32-C3 Super Mini with two independent
DHT11 sensors. Current version: **4.8.0**.

## Wiring

| ESP32-C3 | Function |
| --- | --- |
| GPIO4 | DHT11 #1 DATA |
| GPIO5 | DHT11 #2 DATA |
| 3V3 | Both sensor VCC pins |
| GND | Both sensor GND pins |

Use a separate pull-up resistor for each bare DHT11. Three-pin breakout modules
usually include one.

## Build and upload

```sh
pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

The same firmware can be reused for greenhouse, garage, garden or other nodes.
Name, sensor labels, Wi-Fi and network mode are written through the public USB
configurator after installation.

## Pair with the station

1. Install or update the node firmware.
2. Close every Serial Monitor.
3. Use the website USB configurator to write and verify settings.
4. Download the generated `.node.json` profile.
5. Import that profile into the station Settings page.
6. Physically unlock the station and save.

Station and node must be in the same reachable 2.4 GHz LAN. Client isolation
must be disabled. DHCP with the generated `.local` hostname is recommended;
static IPv4 remains available as an advanced option.

The node samples both sensors in the background and returns cached results
quickly. Requests from the station are authenticated with HMAC-SHA256 using a
unique per-node secret. The node never starts a configuration access point.
