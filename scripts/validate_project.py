#!/usr/bin/env python3
"""Offline project and generated-asset checks for release 4.10."""
from __future__ import annotations

import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
VERSION = "4.10.0"


def require(text: str, fragment: str, message: str) -> None:
    assert fragment in text, message


def integer_constant(text: str, name: str) -> int:
    match = re.search(rf"{re.escape(name)}\s*=\s*(\d+)", text)
    assert match, f"Missing integer constant {name}"
    return int(match.group(1))


def check() -> None:
    assert not (ROOT / ".github" / "workflows").exists(), (
        "GitHub Actions must not be used; Cloudflare Pages is the only builder"
    )
    headers = (ROOT / "web/_headers").read_text()
    require(headers, "/manifest-*.json", "Manifest cache rule is missing")
    require(headers, "Cache-Control: no-store",
            "Firmware manifests must not be served from a stale cache")
    assert (ROOT / ".python-version").read_text().strip() == "3.13.3"
    assert (ROOT / "scripts" / "build_pages.sh").is_file()
    root_readme = (ROOT / "README.md").read_text()
    assert "## Cloudflare Pages" not in root_readme
    require(root_readme, "Erase device unchecked", "Update preservation guidance is missing")
    require(root_readme, "Start physical unlock", "Physical unlock instructions are missing")

    node = (ROOT / "firmware/sensor-node/src/main.cpp").read_text()
    assert "WiFi.softAP" not in node and "WiFi.mode(WIFI_AP)" not in node
    require(node, "useStatic", "Optional static IPv4 support is missing")
    require(node, "WiFi.begin(", "DHCP/default station mode is missing")
    require(node, 'MDNS.addService("epaper-node"', "Node mDNS discovery is missing")
    require(node, "mbedtls_md_hmac", "Node HMAC authentication is missing")
    require(node, "ensureRecentSample()", "On-demand sensor sampling is missing")
    require(node, "HTTP/USB request: taking a new DHT sample",
            "Request-driven DHT sampling log is missing")
    require(node, 'json["sampling_mode"] = "on-demand"',
            "Node response does not identify on-demand sampling")
    assert "serviceSampling()" not in node, (
        "Sensor node must not poll DHT11 continuously in the main loop"
    )
    require(node, 'command == "hello"', "USB handshake command is missing")
    require(node, 'command == "status"', "USB verification command is missing")
    require(node, '"ready"', "USB ready beacon is missing")
    require(node, "epaper-weather-node-usb-v1", "USB protocol identity is missing")
    require(node, "secretFingerprint", "Node pairing fingerprint is missing")
    require(node, "serviceSerialReadyBeacon()", "USB ready beacon service is missing")
    require(node, "pollSerial(Serial0", "UART0 provisioning fallback is missing")
    require(node, "Serial.setRxBufferSize(4096)", "Native USB RX buffer is too small")
    require(node, "Serial0.setRxBufferSize(4096)", "UART0 RX buffer is too small")
    require(node, "stopNetworkServices()", "Sensor node service reset is missing")
    require(node, "server.stop()", "HTTP server must stop after Wi-Fi loss")
    require(node, "WiFi.disconnect(false, false)",
            "Sensor node must rebuild the Wi-Fi connection")
    require(node, "latestCycleOk", "Last-good DHT sample retention is missing")
    require(node, "consecutiveFailures", "DHT failure diagnostics are missing")
    require(node, "kSuccessfulSampleCacheMs = 30000",
            "Successful duplicate requests must use the fixed 30-second cache")
    require(node, "kFailedSampleCacheMs", "Failed-sample retry cooldown is missing")
    assert "sampleSeconds" not in node, (
        "The station must be the only component controlling measurement timing"
    )
    handle_readings = node.split("void handleReadings()", 1)[1].split(
        "void handleHealth()", 1
    )[0]
    require(handle_readings, "ensureRecentSample()",
            "The HTTP readings endpoint must trigger the DHT sample")
    node_loop = node.split("void loop()", 1)[1]
    assert "takeSample()" not in node_loop and "readOne(" not in node_loop, (
        "The node loop must wait for requests instead of polling DHT11"
    )
    assert 'server.on("/api/config"' not in node

    station = (ROOT / "firmware/station/src/main.cpp").read_text()
    require(station, "kPhysicalUnlockMs = 3000", "Two-button physical unlock is missing")
    require(station, "const bool bothDown", "MENU + EXIT chord is missing")
    require(station, "Portal::confirmPhysicalUnlock()", "Fresh physical confirmation is missing")
    require(station, "processPortalAction", "Phone control actions are missing")
    require(station, "Data refresh is independent", "Gallery background refresh is missing")
    require(station, "serviceUiDuringBlockingWork",
            "Buttons and portal must remain serviced during retries")
    require(station, "nextWeather = now + 1500UL",
            "Initial network refresh must be deferred until the UI is responsive")
    loop = station.split("void loop()", 1)[1]
    assert "!RuntimeState::galleryMode && !RuntimeState::infoMode" not in loop
    require(station, "Gallery::load", "Offline gallery action is missing")

    gallery = (ROOT / "firmware/station/src/gallery.cpp").read_text()
    require(gallery, 'LittleFS.begin(true, "/littlefs", 10, "littlefs")',
            "LittleFS must mount the custom partition by label")
    require(gallery, 'kDefaultsMarker[] = "/gallery/.defaults-v3"',
            "Default gallery migration marker is missing")
    require(gallery, "/gallery/cyber-hacker.epd", "Retired wallpaper migration is missing")
    require(gallery, "writeEmbeddedImage(i, true)",
            "Firmware updates must refresh embedded defaults")

    ui = (ROOT / "firmware/station/src/display_ui.cpp").read_text()
    require(ui, "printMissingReading", "Missing sensor marker is absent")
    require(ui, "renderInfo(", "Station information screen is absent")
    require(ui, "drawQr(", "E-paper QR codes are absent")
    require(ui, "WEB request -> MENU+EXIT 3s", "Two-step physical instruction is absent")
    assert "!reading.fresh" not in ui, (
        "E-paper must display a bounded last-good remote reading"
    )
    assert "GH CACHE" not in ui and "LIVE" not in ui

    portal = (ROOT / "firmware/station/src/portal.cpp").read_text()
    require(portal, "EmbeddedPortal::kHtml", "Portal must be embedded in firmware")
    require(portal, 'server.on("/api/status"', "Mobile dashboard API is missing")
    require(portal, 'server.on("/api/action"', "Remote action API is missing")
    require(portal, 'server.on("/api/admin/arm"', "Physical challenge API is missing")
    require(portal, 'server.on("/api/admin/session"', "Physical session API is missing")
    require(portal, "physicalChallengeConfirmed", "Button confirmation state is missing")
    require(portal, 'server.header("X-Admin-Token")', "Temporary physical token is missing")
    require(portal, "randomHexToken", "Temporary physical token generation is missing")
    require(portal, "startMdns()", "LAN mDNS management is missing")
    require(portal, "startServer()", "Always-available LAN server is missing")
    require(portal, "enableFallback", "Fallback hotspot support is missing")
    require(portal, "guardedWrite(true)", "Sensitive config guard is missing")
    assert "reading.valid && reading.fresh" not in portal, (
        "Dashboard must display a bounded last-good remote reading"
    )
    assert "Portal filesystem unavailable" not in portal
    root_route = portal.split('server.on("/", HTTP_GET', 1)[1].split(
        'server.on("/api/status"', 1
    )[0]
    assert "authorized()" not in root_route, "Dashboard must open without admin auth"

    settings = (ROOT / "firmware/station/src/settings.cpp").read_text()
    require(settings, "randomNumericPin(8)", "Per-device fallback AP PIN is missing")
    require(settings, 'settings.adminPassword = "admin"', "Initial admin fallback is missing")
    require(settings, "loadSettingsText", "Versioned settings loader is missing")
    require(settings, 'store.getString("backup"', "NVS backup recovery is missing")
    require(settings, 'store.putString("backup"', "NVS backup write is missing")
    require(settings, "sanitizeLoadedSettings", "Legacy settings sanitisation is missing")
    assert "Choose a non-default admin password" not in settings
    assert "Replace the default admin password" not in settings
    require(settings, "validSecret", "Node profile secret validation is missing")

    client = (ROOT / "firmware/station/src/node_client.cpp").read_text()
    require(client, "mbedtls_md_hmac", "Station HMAC request signing is missing")
    require(client, "MDNS.queryHost", "Node .local resolution is missing")
    require(client, "appendSensor", "Configured missing sensors must remain visible")
    require(client, "lastKnownAddresses", "Runtime node IP fallback is missing")
    require(client, '"last-good"', "Last-good node state is missing")
    assert '|| !(entry["fresh"] | false)' not in client, (
        "A transient DHT failure must not discard a bounded last-good sample"
    )
    require(client, "setServiceCallback",
            "Node retries must service the local UI between blocking operations")
    assert "setAuthorization" not in client, "HTTP Basic Auth must not be used for nodes"
    require(client, "WiFiClient client", "Node HTTP client must use an explicit connection")
    require(client, "kNodeNoDataRetryDelayMs", "No-data retry is missing")
    require(client, 'json["sample_duration_ms"]', "Node sample diagnostics are missing")

    portal_html = (ROOT / "firmware/station/assets/portal.html").read_text()
    for tab in ("dashboard", "settings", "gallery", "project"):
        require(portal_html, f'data-tab="{tab}"', f"Missing portal tab: {tab}")
    require(portal_html, "Import node profile", "Node profile import is missing")
    require(portal_html, "createImageBitmap", "Robust image decoding is missing")
    require(portal_html, "center-crops", "Image auto-crop guidance is missing")
    require(portal_html, "25 MB", "Image size limit is not documented")
    require(portal_html, "sensorRows.slice(0, 5)", "Phone preview sensor limit changed")
    require(portal_html, "Start physical unlock", "Physical unlock control is missing")
    require(portal_html, "/api/admin/arm", "Browser challenge arm call is missing")
    require(portal_html, "Waiting for buttons", "Physical wait state is missing")
    require(portal_html, "weatherAdminPhysical", "Temporary browser token storage is missing")
    assert "Replace the default WEB PASS before saving" not in portal_html
    require(portal_html, "weatherIconSvg", "Graphical web weather icons are missing")
    require(portal_html, "reading-humidity", "Temperature/humidity separation is missing")
    require(portal_html, "Network requirement:", "Station node-LAN requirement is missing")
    require(portal_html, "LAST GOOD READING", "Last-good sensor status is missing")

    public_setup = (ROOT / "web/node-setup.js").read_text()
    require(public_setup, "downloadProfile", "Pairing profile download is missing")
    require(public_setup, "downloadNodeProfile", "Manual profile download is missing")
    require(public_setup, "serialProtocol", "USB protocol validation is missing")
    require(public_setup, "verifyPairingDraft", "Pairing-profile recovery is missing")
    require(public_setup, "for (let attempt = 1; attempt <= 2", "USB reopen retry is missing")
    require(public_setup, "command: 'hello'", "USB node handshake is missing")
    require(public_setup, "command: 'status'", "USB node verification is missing")
    require(public_setup, "writeSerialFrame", "Chunked USB writer is missing")
    require(public_setup, "const chunkSize = 64", "USB frames must be chunked")
    require(public_setup, "same local Wi-Fi/IoT network", "Same-LAN guidance is missing")
    assert "sampleSeconds" not in public_setup, (
        "The station, not the node setup form, must control the sensor schedule"
    )
    assert "await port.setSignals" not in public_setup

    public_html = (ROOT / "web/index.html").read_text()
    require(public_html, 'manifest="manifest-station.json"', "Station installer is missing")
    require(public_html, 'manifest="manifest-node.json"', "Node installer is missing")
    assert "manifest-station-update" not in public_html
    assert "manifest-station-factory" not in public_html
    require(public_html, "Erase device", "Erase checkbox guidance is missing")
    require(public_html, 'id="downloadNodeProfile"', "Manual profile download is missing")
    require(public_html, 'class="network-stems" aria-hidden="true"',
            "Corrected architecture connector is missing")
    assert "assets/gallery/cyber-hacker.webp" not in public_html
    require(public_html, "assets/gallery/vintage-mainframe.webp",
            "Replacement gallery preview and social image are missing")
    require(public_html, "The node waits for the station",
            "Request-driven node explanation is missing")
    assert "sampleSeconds" not in public_html, (
        "The node setup page must not expose a fake sampling interval"
    )

    station_sources = "\n".join(
        path.read_text() for path in (ROOT / "firmware/station/src").glob("*.cpp")
    )
    assert "setInsecure(" not in station_sources

    local_sensor = (ROOT / "firmware/station/src/local_sensor.cpp").read_text()
    require(local_sensor, "cooperativeDelay",
            "DHT retry delays must not freeze the buttons or portal")
    weather_service = (ROOT / "firmware/station/src/weather_service.cpp").read_text()
    require(weather_service, "setServiceCallback",
            "Weather retries must service the local UI")

    station_ini = (ROOT / "firmware/station/platformio.ini").read_text()
    node_ini = (ROOT / "firmware/sensor-node/platformio.ini").read_text()
    require(station_ini, "esp32-s3-devkitc-1", "Wrong station target")
    require(station_ini, "8MB", "Station flash size must be explicit")
    require(station_ini, "prebuild_assets.py", "Embedded asset prebuild is missing")
    app_config = (ROOT / "firmware/station/include/app_config.h").read_text()
    require(app_config, "kNodeHttpTimeoutMs = 18000",
            "On-demand DHT response timeout is too short")
    require(app_config, "kNodeHttpAttempts = 3",
            "Node network retry count is too small")
    require(app_config, "kNodeNoDataRetries = 1",
            "No-data retry policy is missing")
    node_timeout = integer_constant(app_config, "kNodeHttpTimeoutMs")
    dht_attempts = integer_constant(node, "kDhtAttempts")
    dht_retry = integer_constant(node, "kDhtRetryMs")
    dht_startup = integer_constant(node, "kDhtStartupDelayMs")
    failed_cache = integer_constant(node, "kFailedSampleCacheMs")
    no_data_delay = integer_constant(app_config, "kNodeNoDataRetryDelayMs")
    assert node_timeout > dht_startup + (dht_attempts - 1) * dht_retry + 2000, (
        "Station timeout does not cover the slowest on-demand DHT cycle"
    )
    assert no_data_delay > failed_cache, (
        "The station would retry before the node's failed-sample cooldown expires"
    )
    require(node_ini, "esp32-c3-devkitm-1", "Wrong sensor-node target")
    require(node_ini, "ARDUINO_USB_CDC_ON_BOOT=1", "ESP32-C3 native USB CDC is missing")
    require(node_ini, "monitor_dtr = 0", "PlatformIO monitor must not assert DTR")
    require(node_ini, "monitor_rts = 0", "PlatformIO monitor must not assert RTS")

    sources = json.loads((ROOT / "assets/gallery_sources.json").read_text())
    assert len(sources) == 10 and len({item["name"] for item in sources}) == 10
    assert sources[0]["name"] == "vintage-mainframe"
    assert sources[0]["license"].lower().startswith("public domain")
    assert sources[0]["page"].startswith("https://commons.wikimedia.org/")
    assert all(item.get("license") for item in sources)
    assert sum(item["license"] == "Unsplash License" for item in sources) == 9
    assert (ROOT / "PHOTO_CREDITS.md").is_file()

    packer = (ROOT / "scripts/pack_firmware.py").read_text()
    require(packer, '"new_install_prompt_erase": True', "Erase prompt is missing")
    require(packer, '{"path": boot_path, "offset": 0x0000}', "Bootloader part is missing")
    require(packer, '{"path": partition_path, "offset": 0x8000}', "Partition part is missing")
    require(packer, '{"path": app_path, "offset": 0x10000}', "Application part is missing")
    assert "littlefs.bin" not in packer, "Installer must preserve custom images when erase is clear"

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
        for device, family in (("station", "ESP32-S3"), ("node", "ESP32-C3")):
            path = dist / f"manifest-{device}.json"
            assert path.is_file(), path
            manifest = json.loads(path.read_text())
            assert manifest["version"] == VERSION
            assert manifest["new_install_prompt_erase"] is True
            assert VERSION not in manifest["name"]
            build = manifest["builds"][0]
            assert build["chipFamily"] == family
            assert [part["offset"] for part in build["parts"]] == [0, 0x8000, 0x10000]
            assert len(build["parts"]) == 3
            for part in build["parts"]:
                assert (dist / part["path"]).is_file(), part
        assert not list(dist.glob("manifest-*-factory.json"))
        assert not list(dist.glob("manifest-*-update.json"))
        assert len(list((dist / "assets/gallery").glob("*.webp"))) == 10
        assert (dist / "node-setup.js").is_file()

    print("Project validation passed", "(gallery generated)" if "--gallery-ready" in sys.argv else "")


if __name__ == "__main__":
    check()
