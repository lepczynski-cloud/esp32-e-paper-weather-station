# ESP32-C3 Super Mini dual-DHT11 node

One read-only Wi-Fi sensor server on every ESP32-C3. Flash the **same firmware**
to each board, then provision its **own fixed IPv4, name, sensor labels and
API credentials through physical USB serial**, using the main project's
public website. No SoftAP and no DHCP exist in the sensor-node firmware.

| ESP32-C3 | DHT11 #1 | DHT11 #2 |
| --- | --- | --- |
| 3V3 | VCC | VCC |
| GND | GND | GND |
| GPIO4 | DATA | - |
| GPIO5 | - | DATA |

Use a 4.7–10 kΩ pull-up per bare DHT11. Many three-pin breakout boards already
include the resistor. Keep outdoor electronics in a ventilated, rainproof
housing and do not share the two sensor data wires.

To compile/open in CLion: `platformio.ini`, then:

```
pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

After flashing, open `https://weather-station.lepczynski.it/#node-setup` in
Chrome/Edge, set the static IP (e.g. 192.168.100.60), subnet, router gateway,
DNS, Wi-Fi SSID/password and a unique API password for the node. After the
web flasher releases USB, select the serial port in the **Write settings via
USB** button. The node saves the settings to NVS and reboots.

USB provisioning message (newline-terminated JSON, 115200 baud) uses
`command`, `ssid`, `wifiPassword`, `nodeName`, `insideName`, `outsideName`,
`apiUser`, `apiPassword`, `ip`, `gateway`, `subnet`, `dns`. Avoid pasting real
passwords into public logs. All fields are validated; API key is at least 12
characters, and a valid private static IPv4 address is required.

To check from your trusted LAN:

```
curl -u station:YOUR_API_PASSWORD http://192.168.100.60/api/v1/health
curl -u station:YOUR_API_PASSWORD http://192.168.100.60/api/v1/readings
```

First request may take up to ~9 seconds while both DHT11s are read with
retries; for 30 seconds the node returns the same sample. Each sensor has its
own `valid`/`fresh` status. HTTP returns only readings and health. **No remote
configuration HTTP route**, no open access point and no MQTT or cloud
connection. The ESP32-C3 uses Wi-Fi modem sleep; it does not deep-sleep since
it must be reachable on demand.

The sensor-node source code is MIT-licensed. Never forward its HTTP port to the
Internet. Use a secure, trusted LAN and unique API credentials.
