# ESP32-C3 Super Mini dual-DHT11 node

Firmware version **4.7.0** turns an ESP32-C3 Super Mini into a read-only Wi-Fi
sensor node with two independent DHT11 inputs. Flash the same firmware to every
node, then give each device its own name and sensor labels through physical USB.
The node never creates a setup access point.

| ESP32-C3 | DHT11 #1 | DHT11 #2 |
| --- | --- | --- |
| 3V3 | VCC | VCC |
| GND | GND | GND |
| GPIO4 | DATA | not connected |
| GPIO5 | not connected | DATA |

Use a 4.7 to 10 kOhm pull-up per bare DHT11. Many three-pin breakout boards
already include the resistor. Keep outdoor electronics in a ventilated,
rain-protected enclosure and never share the two DATA lines.

## Build

```sh
pio run -d firmware/sensor-node
pio run -d firmware/sensor-node -t upload
```

Native USB CDC is enabled at boot so the browser can provision and verify the
node after ESP Web Tools finishes flashing it. Commands are accepted on both
native USB CDC and UART0, covering common Super Mini variants and boards with a
USB-to-UART bridge.

## USB configuration

The node and weather station must ultimately use the same local 2.4 GHz Wi-Fi
or IoT LAN, with client/AP isolation disabled. The computer can flash and write
settings over USB from any network, but it should join the configured LAN when
testing `.local` discovery or opening the station dashboard.


Open `https://weather-station.lepczynski.it/#node-setup` in desktop Chrome or
Edge. The one-page tool can flash, configure and verify the node.

Enter:

- node name,
- both sensor labels,
- home Wi-Fi SSID and password,
- sample interval,
- DHCP or optional advanced static IPv4 settings.

A random 256-bit device secret is generated in the browser. It is written to
NVS together with the node configuration. The page repeatedly performs a USB handshake while the ESP32-C3 application
starts, but deliberately does not toggle DTR/RTS because those control reset and
boot mode on native ESP32-C3 USB Serial/JTAG. Longer configuration messages are
sent in small chunks to enlarged receive buffers, and the page retries until it
receives an identified reply.

After the node confirms a successful NVS write, the browser starts a
`.node.json` pairing-profile download. A **Download pairing profile again**
button remains enabled in that browser tab in case automatic downloads are
blocked. The page also keeps the last confirmed profile in session storage.

If the page reports a timeout after the node may already have saved the values,
press RESET once and choose **Verify node over USB**. Verification can recreate
the pairing profile from the still-open form and the node's confirmed ID. A
short SHA-256 fingerprint confirms that the saved node secret matches the
browser draft before the profile is recreated. The profile does not contain the
home Wi-Fi password.

The recommended network mode is DHCP. Each node publishes a unique hostname:

```text
weather-node-xxxxxx.local
```

A static IPv4 address is available only for networks that require it.

## Verification

After configuration, reconnect over USB and click **Verify node over USB**. The
status response includes:

- saved configuration state,
- Wi-Fi connection state,
- assigned IP,
- `.local` hostname,
- RSSI,
- first and second sensor status.

This confirmation is separate from the initial NVS-write acknowledgement, so a
successful save is not confused with a successful Wi-Fi connection.

## Runtime behaviour

The node measures both DHT11 sensors in the background every 60 seconds by
default. Failed measurements are retried up to four times with 2.2-second
spacing while the web server remains responsive. The station receives the
latest cached result immediately.

Read-only routes:

```text
GET /api/v1/health
GET /api/v1/readings
```

Requests require `X-Node-Id`, a random nonce and an HMAC-SHA256 signature. The
pairing secret is never transmitted over Wi-Fi. There is no remote endpoint for
changing Wi-Fi, network settings or credentials.

The node uses Wi-Fi modem sleep and reconnects automatically. Never forward its
HTTP port to the Internet. Use a trusted home or IoT LAN that permits client to
client communication.

The sensor-node source code is MIT licensed.

## USB troubleshooting

- Close every Serial Monitor before opening the browser configurator.
- Select the normal ESP32-C3 application port. If the diagnostic output says
  `waiting for download`, release BOOT, press RESET once and wait five seconds.
- The project disables DTR/RTS changes in both Web Serial and the PlatformIO
  monitor configuration so opening a console does not intentionally reset the
  node.
- Native USB CDC and UART0 are both supported. The browser reports the selected
  USB VID/PID and includes recent serial output in a timeout message.
