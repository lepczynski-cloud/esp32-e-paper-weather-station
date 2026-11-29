# Security notes

## Local-network model

The station and sensor nodes are designed for a trusted WPA2/WPA3 home or IoT
LAN. Do not expose port 80 through router port forwarding, public DNS,
Cloudflare Tunnel or a public reverse proxy.

The read-only dashboard is available to LAN clients. Display controls, gallery
writes and configuration require either:

- a custom administrator password, or
- a temporary token created by a fresh physical confirmation.

## Physical unlock

Physical unlock is challenge based. The browser first requests a one-minute
challenge, then waits. The station confirms it only after MENU and EXIT are held
together for three seconds. Clicking the web button alone does not grant
access.

A confirmed token exists only in RAM, is scoped to the current browser tab and
expires after ten minutes or restart. It can be used to replace a forgotten
administrator password without entering the old one. A custom password is
optional.

## Installation and preserved data

The browser installer provides one **Erase device** checkbox.

- Unchecked: bootloader, partition table and firmware are updated while NVS
  settings and custom LittleFS images are preserved.
- Checked: the complete flash is erased before installation.

Settings use a versioned JSON document in NVS. A previous valid copy is kept as
a backup, and invalid legacy node entries are disabled instead of preventing
station startup.

## Fallback hotspot

The fallback AP is enabled only for first setup, failed home Wi-Fi or recovery.
It uses a per-device eight-digit WPA2 PIN shown on the e-paper display. After a
successful LAN connection the AP closes while the dashboard remains available
by IP and `.local` hostname.

## Sensor nodes

Each ESP32-C3 receives a unique 256-bit secret over the physical USB connection.
Station requests use HMAC-SHA256 with the node ID, path and nonce. The secret is
not sent over Wi-Fi. Protect the `.node.json` pairing profile because it
contains that secret, although it never contains the Wi-Fi password.

Nodes do not expose a setup AP or remote configuration endpoint. Keep station
and nodes on the same reachable LAN and disable client/AP isolation.

## HTTP and HTTPS

The embedded panel uses HTTP inside the trusted LAN. HTTP Basic Authentication
is not encryption. A shared private TLS key is deliberately not included in the
public repository. Advanced deployments can place the device behind a trusted
local reverse proxy or use a private local certificate authority.

## User images

JPG/JPEG, PNG and WebP files are decoded and converted locally in the browser.
Only the fixed 792 x 272 one-bit frame is uploaded. User images are stored in
LittleFS; selecting **Erase device** removes them.

Report vulnerabilities through GitHub Security Advisories. Do not publish real
passwords, pairing profiles, private network details or sensitive serial logs.
