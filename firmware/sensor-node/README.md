# ESP32-C3 sensor node

Reusable PlatformIO firmware for an ESP32-C3 Super Mini with two independent
DHT11 sensors. Current version: **4.10.0**.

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
2. Close every Serial Monitor using the USB port.
3. Use the website USB configurator to write and verify settings.
4. Download the generated `.node.json` profile.
5. Import the profile in the station Settings page.
6. Physically unlock the station and save.

The station and node must be in the same reachable 2.4 GHz LAN. Client, AP or
guest isolation must be disabled. DHCP with the generated `.local` hostname is
the recommended default.

## Request-driven measurements

The node does not read DHT11 sensors continuously.

1. It stays connected to Wi-Fi in station mode and waits for the main station.
2. The main station sends one authenticated HTTP request at its configured
   sensor interval.
3. The node reads both DHT11 sensors only after that request.
4. Each sensor gets up to four attempts, with 2.2 seconds between attempts.
5. The node returns the new readings and then waits for the next request.

A successful sample is kept for a fixed 30-second duplicate-request cache window. This
means an immediate HTTP retry does not repeat the slow DHT transaction. A failed
or partial attempt gets only a short cooldown, so the station can request one
more physical measurement.

The node preserves the last plausible value when a later DHT read fails and
reports its age. Wi-Fi modem sleep remains enabled while the HTTP server stays
reachable.

## Station retry behaviour

The station allows up to 18 seconds for an on-demand node response, because a
four-attempt DHT11 cycle can take more than six seconds. It retries transient
network failures up to three times. If a valid node reply contains no sensor
data, it waits three seconds and requests one additional sample.

## Serial diagnostics

Use 115200 baud. Normal output includes:

```text
Wi-Fi connected: Home-IoT, IP 192.168.100.60
Sensor node ready: Greenhouse, weather-node-xxxxxx.local, IP ...
HTTP/USB request: taking a new DHT sample
On-demand DHT sample attempt 1/4
DHT inside OK: 24.3 C, 63.0 %
DHT outside OK: 18.7 C, 75.0 %
On-demand sample 8 complete in 64ms: GPIO4=OK age=0s; GPIO5=OK age=0s
```

A quick repeated request should show:

```text
HTTP request: returning cached sample 8 (3s old)
```

`LAST-GOOD` means the latest requested measurement failed, but a recent valid
value remains. `NO-DATA` means the sensor has never returned a plausible value.
