#!/usr/bin/env python3
"""Offline project and generated-asset checks for release 4.7."""
from __future__ import annotations

import json
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
VERSION = "4.7.0"


def require(text: str, fragment: str, message: str) -> None:
    assert fragment in text, message


def check() -> None:
    assert not (ROOT / ".github" / "workflows").exists(), (
        "GitHub Actions must not be used; Cloudflare Pages is the only builder"
    )
    assert (ROOT / ".python-version").read_text().strip() == "3.13.3"
    assert (ROOT / "scripts" / "build_pages.sh").is_file()
    repository_readme = (ROOT / "README.md").read_text()
    assert "## Cloudflare Pages" not in repository_readme, (
        "Cloudflare account setup belongs in release/chat instructions, not the repository"
    )

    node = (ROOT / "firmware/sensor-node/src/main.cpp").read_text()
    assert "WiFi.softAP" not in node and "WiFi.mode(WIFI_AP)" not in node
    require(node, "useStatic", "Optional static IPv4 support is missing")
    require(node, "WiFi.begin(", "DHCP/default station mode is missing")
    require(node, 'MDNS.addService("epaper-node"', "Node mDNS discovery is missing")
    require(node, "mbedtls_md_hmac", "Node HMAC authentication is missing")
    require(node, "serviceSampling()", "Background sensor sampling is missing")
    require(node, 'command == "hello"', "USB handshake command is missing")
    require(node, 'command == "status"', "USB verification command is missing")
    require(node, '"ready"', "USB ready beacon is missing")
    require(node, "epaper-weather-node-usb-v1", "USB protocol identity is missing")
    require(node, "secretFingerprint", "Node pairing fingerprint is missing")
    require(node, "serviceSerialReadyBeacon()", "USB ready beacon service is missing")
    require(node, "pollSerial()", "Sensor node USB provisioning is missing")
    require(node, "pollSerial(Serial0", "UART0 provisioning fallback is missing")
    require(node, "Serial0.begin(115200)", "UART0 must be initialised")
    require(node, "Serial.setRxBufferSize(4096)", "Native USB RX buffer is too small")
    require(node, "Serial0.setRxBufferSize(4096)", "UART0 RX buffer is too small")
    require(node, "WiFi.reconnect()", "Sensor node reconnect logic is missing")
    require(node, 'response["reply"]', "USB replies must identify the command")
    assert 'server.on("/api/config"' not in node

    station = (ROOT / "firmware/station/src/main.cpp").read_text()
    require(station, "kPhysicalUnlockMs = 3000", "Two-button physical unlock is missing")
    require(station, "const bool bothDown", "MENU + EXIT chord is missing")
    require(station, "Portal::enableWindow()", "Physical settings window action is missing")
    require(station, "processPortalAction", "Phone control actions are missing")
    require(station, "Data refresh is independent", "Gallery background refresh is missing")
    assert "!RuntimeState::galleryMode && !RuntimeState::infoMode" not in station.split("void loop()", 1)[1], (
        "Scheduled updates must not stop in gallery or info mode"
    )
    require(station, "Gallery::load", "Offline gallery action is missing")

    gallery_source = (ROOT / "firmware/station/src/gallery.cpp").read_text()
    require(
        gallery_source,
        'LittleFS.begin(true, "/littlefs", 10, "littlefs")',
        "LittleFS must mount the custom partition by its actual label",
    )

    ui = (ROOT / "firmware/station/src/display_ui.cpp").read_text()
    require(ui, "printMissingReading", "Missing sensor marker is absent")
    require(ui, "renderInfo(", "Station information screen is absent")
    require(ui, "drawQr(", "E-paper QR codes are absent")
    require(ui, "MENU+EXIT 3s", "Physical recovery instruction is absent")
    assert "GH CACHE" not in ui and "LIVE" not in ui

    portal = (ROOT / "firmware/station/src/portal.cpp").read_text()
    require(portal, "EmbeddedPortal::kHtml", "Portal must be embedded in firmware")
    require(portal, 'server.on("/api/status"', "Mobile dashboard API is missing")
    require(portal, 'server.on("/api/action"', "Remote action API is missing")
    require(portal, 'server.on("/api/admin/session"', "Physical recovery API is missing")
    require(portal, 'server.header("X-Admin-Token")', "Temporary physical token is missing")
    require(portal, "randomHexToken", "Temporary physical token generation is missing")
    require(portal, "startMdns()", "LAN mDNS management is missing")
    require(portal, "startServer()", "Always-available LAN server is missing")
    require(portal, "enableFallback", "Fallback hotspot support is missing")
    require(portal, "settings.apPassword", "Separate setup AP password is missing")
    require(portal, "settings.adminPassword", "Separate web password is missing")
    require(portal, "adminWindowOpen", "Physical settings window is missing")
    require(portal, "guardedWrite(true)", "Sensitive config writes must require the physical window")
    assert "Portal filesystem unavailable" not in portal
    root_route = portal.split('server.on("/", HTTP_GET', 1)[1].split('server.on("/api/status"', 1)[0]
    assert "authorized()" not in root_route, "Read-only dashboard must open without admin authentication"

    settings = (ROOT / "firmware/station/src/settings.cpp").read_text()
    require(settings, "randomNumericPin(8)", "Easy per-device fallback AP PIN is missing")
    require(settings, 'settings.adminPassword = "admin"', "Documented fresh admin password is missing")
    require(settings, "adminPasswordIsDefault", "Default-password state is missing")
    require(settings, "must be different", "Password separation check is missing")
    require(settings, "Choose a non-default admin password", "Forced replacement of the default password is missing")
    require(settings, "validSecret", "Node profile secret validation is missing")
    require(settings, '"host"', "Node hostname storage is missing")

    client = (ROOT / "firmware/station/src/node_client.cpp").read_text()
    require(client, "mbedtls_md_hmac", "Station HMAC request signing is missing")
    require(client, "MDNS.queryHost", "Node .local resolution is missing")
    require(client, "appendSensor", "Configured missing sensors must remain visible")
    assert "setAuthorization" not in client, "HTTP Basic Auth must not be used for nodes"

    portal_html = (ROOT / "firmware/station/assets/portal.html").read_text()
    for tab in ("dashboard", "settings", "gallery", "project"):
        require(portal_html, f'data-tab="{tab}"', f"Missing portal tab: {tab}")
    require(portal_html, "Import node profile", "Node profile import is missing")
    require(portal_html, "createImageBitmap", "Robust image decoding is missing")
    require(portal_html, "center-crops", "Image auto-crop guidance is missing")
    require(portal_html, "25 MB", "Image size limit is not documented")
    require(portal_html, "sensorRows.slice(0, 5)", "Phone preview sensor limit changed unexpectedly")
    require(portal_html, "adminWindowState", "Physical settings window status is missing")
    require(portal_html, "Use physical unlock", "Password recovery control is missing")
    require(portal_html, "weatherAdminPhysical", "Temporary browser token storage is missing")
    require(portal_html, "default WEB PASS", "Default-password warning is missing")
    require(portal_html, "weatherIconSvg", "Graphical web weather icons are missing")
    require(portal_html, "reading-humidity", "Temperature/humidity separation is missing")
    require(portal_html, "Network requirement:", "Station node-LAN requirement is missing")
    assert "return ({clear: 'SUN'" not in portal_html

    public_setup = (ROOT / "web/node-setup.js").read_text()
    require(public_setup, "downloadProfile", "Pairing profile download is missing")
    require(public_setup, "downloadNodeProfile", "Manual pairing profile control is missing")
    require(public_setup, "profileSessionKey", "Pairing profile recovery storage is missing")
    require(public_setup, "draftSessionKey", "Pending pairing data recovery is missing")
    require(public_setup, "serialProtocol", "USB protocol validation is missing")
    require(public_setup, "verifyPairingDraft", "Pairing-profile recovery verification is missing")
    require(public_setup, "for (let attempt = 1; attempt <= 2", "Automatic USB reopen retry is missing")
    require(public_setup, "command: 'hello'", "USB node handshake is missing")
    require(public_setup, "retryEveryMs", "USB command retry logic is missing")
    assert "await port.setSignals" not in public_setup, "Web Serial must not toggle ESP32-C3 DTR/RTS"
    require(public_setup, "refreshedAuthorisedPort", "USB re-enumeration recovery is missing")
    require(public_setup, "serialTimeoutDetail", "USB diagnostic output is missing")
    require(public_setup, "writeSerialFrame", "Chunked USB command writer is missing")
    require(public_setup, "const chunkSize = 64", "USB frames must be chunked")
    require(public_setup, "command: 'status'", "USB node verification is missing")
    require(public_setup, "useStatic", "DHCP/static selector support is missing")
    require(public_setup, "randomSecret", "Per-node secret generation is missing")
    require(public_setup, "same local Wi-Fi/IoT network", "USB same-LAN guidance is missing")
    require(public_setup, "response.ssid", "USB status must report the configured SSID")
    public_html = (ROOT / "web/index.html").read_text()
    require(public_html, 'id="downloadNodeProfile"', "Manual profile download button is missing")
    require(public_html, 'class="network-stems" aria-hidden="true"', "Corrected architecture connector is missing")
    require(public_html, "Required network setup:", "Prominent same-LAN setup guidance is missing")
    public_css = (ROOT / "web/style.css").read_text()
    require(public_css, ".network-stems:before", "Architecture centre stem is missing")
    assert "border-left:2px solid #67958a;border-right:2px solid #67958a" not in public_css

    station_sources = "\n".join(
        path.read_text() for path in (ROOT / "firmware/station/src").glob("*.cpp")
    )
    assert "setInsecure(" not in station_sources

    station_ini = (ROOT / "firmware/station/platformio.ini").read_text()
    node_ini = (ROOT / "firmware/sensor-node/platformio.ini").read_text()
    require(station_ini, "esp32-s3-devkitc-1", "Wrong station target")
    require(station_ini, "8MB", "Station flash size must be explicit")
    require(station_ini, "ricmoo/QRCode@0.0.1", "QRCode dependency is missing")
    require(station_ini, "prebuild_assets.py", "Embedded asset prebuild is missing")
    require(node_ini, "esp32-c3-devkitm-1", "Wrong sensor-node target")
    require(node_ini, "ARDUINO_USB_CDC_ON_BOOT=1", "ESP32-C3 native USB CDC must start on boot")
    require(node_ini, "monitor_dtr = 0", "PlatformIO monitor must not assert DTR")
    require(node_ini, "monitor_rts = 0", "PlatformIO monitor must not assert RTS")

    sources = json.loads((ROOT / "assets/gallery_sources.json").read_text())
    assert len(sources) == 10 and len({item["name"] for item in sources}) == 10
    assert all(
        item["page"].startswith("https://unsplash.com/photos/")
        and item["image"].startswith("https://images.unsplash.com/")
        for item in sources
    )
    assert (ROOT / "PHOTO_CREDITS.md").is_file()

    if "--gallery-ready" in sys.argv or "--bundled" in sys.argv:
        device = ROOT / "firmware/station/data/gallery"
        web = ROOT / "web/assets/gallery"
        images = list(device.glob("*.epd"))
        assert len(images) == 10, "Ten generated EPD images are required"
        for item in sources:
            frame = device / f'{item["name"]}.epd'
            raw = frame.read_bytes()
            assert len(raw) == 26936
            assert raw[:8] == b"EPD1" + struct.pack("<HH", 792, 272)
            assert (web / f'{item["name"]}.webp').is_file()
        assert len(json.loads((ROOT / "web/gallery.json").read_text())) == 10
        generated_portal = ROOT / "firmware/station/include/generated_portal.h"
        generated_gallery = ROOT / "firmware/station/include/generated_gallery.h"
        assert generated_portal.is_file() and generated_gallery.is_file()
        require(generated_portal.read_text(), "EmbeddedPortal", "Portal header invalid")
        require(generated_gallery.read_text(), "kCount", "Gallery header invalid")

    if "--bundled" in sys.argv:
        dist = ROOT / "dist"
        assert dist.exists()
        for device in ("station", "node"):
            for mode in ("factory", "update"):
                path = dist / f"manifest-{device}-{mode}.json"
                assert path.is_file(), path
                manifest = json.loads(path.read_text())
                assert manifest["version"] == VERSION
                assert VERSION not in manifest["name"], "Manifest name must not repeat the version"
                for part in manifest["builds"][0]["parts"]:
                    assert (dist / part["path"]).is_file(), part
        assert len(list((dist / "assets/gallery").glob("*.webp"))) == 10
        assert (dist / "node-setup.js").is_file()

    print("Project validation passed", "(gallery generated)" if "--gallery-ready" in sys.argv else "")


if __name__ == "__main__":
    check()
