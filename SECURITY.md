# Security notes

This project keeps public source code and local secrets separate. The static
website, browser installers and manifests do not contain SSIDs, passwords,
device secrets or deployment tokens.

## Main station

A fresh station uses two distinct initial credentials:

- a per-device eight-digit WPA2 fallback-AP PIN,
- the documented initial web administrator password `admin`.

The fallback PIN is shown on the e-paper display and is used only to join the
temporary setup hotspot. The initial web password is intentionally easy for a
first local setup, but the portal requires it to be replaced before normal
settings are saved. Once the station has been configured, the unchanged
default password cannot authorize sensitive writes unless a physical
administration window is open.

The fallback AP is used for first setup and recovery after a failed home Wi-Fi
connection. After the station joins home Wi-Fi, the AP closes while the
management server remains available on the trusted LAN by IP and `.local`
hostname.

Holding MENU and EXIT together for three seconds opens a ten-minute physical
administration window. During that window the local page can request a random,
in-memory browser token. The token permits changing a forgotten administrator
password without disclosing the old password. It is not stored in NVS and is
cleared when the window closes or the station restarts.

A firmware-only update preserves credentials already in NVS. It does not reset
an older administrator password to `admin`.

The read-only Dashboard is intentionally available to local LAN clients without
administrator credentials. Gallery writes and display controls require HTTP
Basic Authentication or the temporary physical token, a custom write header
and same-origin validation. Network and node configuration changes additionally
require the physical ten-minute settings window.

HTTP Basic Authentication is not transport encryption. Keep the station on a
trusted WPA2/WPA3 home or IoT network and do not expose port 80 through router
port forwarding, a public DNS record, Cloudflare Tunnel or a public reverse
proxy.

The default firmware does not bundle a shared HTTPS private key. A self-signed
certificate from a public repository would not establish trusted device
identity and would trigger browser warnings. Advanced users who require HTTPS
should use their own local certificate authority or a trusted LAN reverse proxy
with access restricted to the device network.

The management HTML and default gallery are embedded in the application. A
missing LittleFS image cannot replace the portal with an unauthenticated error
page. LittleFS stores only user-added pictures and can be formatted during
filesystem recovery.

## ESP32-C3 nodes

A sensor node never starts a setup AP. Configuration is accepted only over the
physical USB serial connection. DHCP with a unique `.local` hostname is the
default; optional static IPv4 can be selected in the advanced setup fields.

The USB protocol uses explicit `hello`, `ready`, `configure` and `status`
replies. The website retries commands while the native USB interface is
starting and enables a manual pairing-profile download after a confirmed save
or verification. A short SHA-256 secret fingerprint must match before a lost
profile can be reconstructed. The pending pairing draft and last confirmed
profile are retained only in browser session storage.

Every node receives a separate random 256-bit secret. The station signs
read-only requests with HMAC-SHA256 using the node ID, path and a one-time
nonce. The secret itself is never sent over Wi-Fi. Replayed recent nonces are
rejected. There is no remote route for changing Wi-Fi, IP settings or secrets.

Pair nodes by importing the `.node.json` profile produced by the USB setup
page. Protect that profile because it contains the node secret. It does not
contain the home Wi-Fi password. Delete unused copies after pairing or store
them with other device credentials.

Use a network that permits the station and nodes to communicate. Many guest
networks enable client isolation and will block this design. Never forward a
node HTTP port to the Internet.

## Stored data and physical access

Station settings, Wi-Fi credentials and node secrets are stored in ESP32 NVS.
User images are stored in LittleFS. A factory erase removes them. Physical
access to flash can permit data recovery unless ESP32 secure boot and flash
encryption are separately configured.

## Browser image conversion

Custom JPG/JPEG, PNG and WebP images are decoded and converted locally in the
browser. Only the fixed one-bit 792 x 272 EPD representation is uploaded to the
station. The default 25 MB limit reduces memory-exhaustion risk on phones, but
users should still avoid unusually large or untrusted image files.

## Build-time images

The gallery build downloads credited source photographs from third parties.
Sources and terms are recorded in `PHOTO_CREDITS.md`. The photographs are not
CC0 unless their individual source says otherwise and retain their upstream
conditions.

Report vulnerabilities through GitHub Security Advisories after repository
publication. Never include real passwords, pairing profiles, private network
topology or serial logs containing credentials in public issues.
