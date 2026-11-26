# Security notes

This project intentionally keeps firmware and secrets separate. The public
static Cloudflare website and browser install manifests do not contain SSIDs,
passwords or tokens. The generic ESP32-C3 firmware boots unconfigured; **no
Wi-Fi AP is created by a C3, even if its Wi-Fi connection fails**. Each C3 is
provisioned physically using USB and the browser Web Serial API. Its static IP
and credentials are stored locally in NVS.

The weather station opens a WPA2 configuration AP on its first boot or on an
explicit **2.5-second rotary-button hold**, then closes the configuration
window after ten minutes. It uses a random setup password shown on the device.
Administrative writes require HTTP Basic Auth and a custom request header,
with an origin check. This helps with cross-site attacks but does not provide
transport encryption.

C3 endpoints only support authenticated read-only `health` and `readings`.
They use HTTP Basic authentication without TLS. **Keep both boards on a
trusted WPA2/WPA3 LAN** and never publish port 80 via router forwarding,
Cloudflare Tunnel, VPN sharing, public reverse proxy, or a public DNS record.
Use distinct strong API passwords for different nodes. There is no remote C3
network reconfiguration endpoint because plaintext HTTP would disclose secrets.

Before assigning a static IPv4 address, verify your subnet and router gateway,
then choose an unused IP outside your DHCP range. Duplicate IPs can break
connectivity. Lost Wi-Fi does not cause a node to expose an AP automatically.
Restore a nonfunctional node's configuration by connecting its USB cable and
sending a new serial configuration from the website.

The custom ESP32 partition layout stores settings in local NVS and images in
LittleFS. A full factory reflash can erase that data, depending on the flashing
option. Back up settings before changing partition layouts. Physical access
to ESP32 flash may permit recovery of data unless flash encryption is enabled.

The gallery downloads free-use photographs from a third party during builds.
The source URLs and permissions are recorded in `PHOTO_CREDITS.md`; none of
the photographs are automatically licensed as CC0. Review the upstream image
and API terms before commercial redistribution.

Report security vulnerabilities privately through GitHub Security Advisories
when the repository is created. Do not include passwords, serial logs with
credentials or private LAN topology in public issue reports.
