# ESP32-C3 sensor node

Reusable PlatformIO firmware for an ESP32-C3 Super Mini with two independent
DHT11 sensors. Current version: **4.9.0**.

## Wiring

| ESP32-C3 | Function |
| --- | --- |
| GPIO4 | DHT11 sensor #1 DATA |
| GPIO5 | DHT11 sensor #2 DATA |
| 3V3 | Both sensor VCC pins |
| GND | Both sensor GND pins |

Use a separate 4.7-10 kOhm pull-up resistor for each bare DHT11. Most three-pin
breakout modules already include one. Never join the DATA lines.

## Build and upload

```sh
pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

The same firmware can be reused for a greenhouse, garage, garden or another
location. Wi-Fi, node name, sensor labels and optional static IPv4 are written
through the website USB configurator.

## Pair with the station

1. Install or update the node firmware.
2. Close every Serial Monitor.
3. Use the website USB configurator to write and verify settings.
4. Download the generated `.node.json` profile.
5. Import the profile into the station Settings page.
6. Physically unlock the station and save.

The station and node must be in the same reachable 2.4 GHz LAN. Client/AP/guest
isolation must be disabled. DHCP with the generated `.local` hostname is the
recommended default.

## Sampling and reconnect behaviour

- Both DHT11 sensors are sampled in the background.
- Each cycle makes up to four attempts with 2.2 seconds between attempts.
- A failed cycle keeps the previous plausible measurement and reports its age.
- The station accepts that value for up to two hours.
- After any Wi-Fi disconnect, the node stops and recreates its HTTP server and
  mDNS responder after reconnecting.
- Requests are authenticated with HMAC-SHA256 using a unique per-node secret.
- The node never starts a configuration access point.

## Serial diagnostics

Use 115200 baud. Normal messages include:

```text
Wi-Fi connected: Home-IoT, IP 192.168.100.60
Sensor node ready: Greenhouse, weather-node-xxxxxx.local, IP ...
Sensor sample 12: GPIO4=OK age=0s failures=0; GPIO5=OK age=0s failures=0
```

Possible sample states:

- `OK`: the latest cycle updated the value
- `LAST-GOOD`: the latest cycle failed, but a recent valid value remains
- `NO-DATA`: no valid reading has ever been obtained

Repeated `LAST-GOOD` or `NO-DATA` usually indicates wiring, insufficient pull-up,
condensation, power instability or a faulty DHT11.
