# Security notes

This project keeps public source code and local secrets separate. The static
Cloudflare website, browser installers and manifests do not contain SSIDs,
passwords or deployment tokens.

## Main station

On first boot, or after an explicit 2.5-second rotary-button hold, the station
opens a WPA2 setup AP. It generates and stores two different credentials:

- the AP Wi-Fi password,
- the web administrator password.

Both are displayed only on the physical e-paper setup page and serial log. The
configured AP closes after 10 minutes. Administrative writes require HTTP Basic
Authentication, a custom write header and same-origin validation.

The local panel currently uses HTTP, not HTTPS. A device-local HTTPS server at
`192.168.4.1` would normally use a self-signed certificate, which phones do not
trust without manually installing a CA. Do not treat Basic Auth as transport
encryption. Use the panel only through its temporary WPA2 AP and never expose
port 80 through forwarding, a public DNS record, Cloudflare Tunnel or a public
reverse proxy.

The management HTML and default gallery are embedded in the application. A
missing LittleFS image cannot replace the portal with an unauthenticated error
page. LittleFS is used for local custom images and may be formatted when mount
recovery is required.

## ESP32-C3 nodes

A sensor node never starts a setup AP and never uses DHCP. It is provisioned
over physical USB serial with a private static IPv4 address and unique API
password. Its HTTP service exposes authenticated read-only health and readings
routes. There is no remote endpoint for changing Wi-Fi, static IP or API
credentials.

Keep all devices on a trusted WPA2/WPA3 LAN. Use distinct strong API passwords
for nodes. Never forward a node's HTTP port to the Internet. Reconfigure a node
by connecting its USB cable and using the website's local Web Serial tool.

Before assigning a static address, verify the router gateway and subnet, choose
an unused address, and preferably exclude that address from the DHCP pool.
Duplicate IPv4 addresses can disrupt both devices.

## Stored data and physical access

Station settings, Wi-Fi credentials and node credentials are stored in ESP32
NVS. User images are stored in LittleFS. A factory erase removes them. Physical
access to flash can permit data recovery unless ESP32 secure boot and flash
encryption are separately configured.

## Build-time images

The gallery build downloads credited source photographs from third parties.
Sources and terms are recorded in `PHOTO_CREDITS.md`. The photographs are not
automatically CC0 and retain their upstream conditions.

Report vulnerabilities through GitHub Security Advisories after repository
publication. Never include real passwords, private network topology or serial
logs containing credentials in public issues.
