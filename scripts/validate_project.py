#!/usr/bin/env python3
"""Offline project and generated-asset checks."""
from __future__ import annotations

import json
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]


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
    require(node, "WiFi.config(", "Sensor node must use configured static IPv4")
    require(node, "pollSerial()", "Sensor node USB provisioning is missing")
    require(node, "WiFi.reconnect()", "Sensor node reconnect logic is missing")
    require(node, "loadConfig()", "Sensor node persistent config is missing")
    assert 'server.on("/api/config"' not in node

    station = (ROOT / "firmware/station/src/main.cpp").read_text()
    require(station, "kHoldApMs = 2500", "Long-press AP action is missing")
    require(station, "processPortalAction", "Phone control actions are missing")
    require(station, "Portal::enableWindow()", "Temporary AP action is missing")
    assert "if (Portal::needsSetup()) return;" not in station, (
        "Buttons must remain active during first-run setup"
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
    assert "GH CACHE" not in ui and "LIVE" not in ui

    portal = (ROOT / "firmware/station/src/portal.cpp").read_text()
    require(portal, "EmbeddedPortal::kHtml", "Portal must be embedded in firmware")
    require(portal, 'server.on("/api/status"', "Mobile dashboard API is missing")
    require(portal, 'server.on("/api/action"', "Remote action API is missing")
    require(portal, "settings.apPassword", "Separate setup AP password is missing")
    require(portal, "settings.adminPassword", "Separate web password is missing")
    assert "Portal filesystem unavailable" not in portal

    settings = (ROOT / "firmware/station/src/settings.cpp").read_text()
    require(settings, "randomPassword(14)", "Generated AP password is missing")
    require(settings, "randomPassword(16)", "Generated web password is missing")
    require(settings, "must be different", "Password separation check is missing")

    client = (ROOT / "firmware/station/src/node_client.cpp").read_text()
    require(client, "void appendSensor(", "C++11-safe entry helper is missing")
    assert client.count("appendSensor(shortName(") == 4
    assert "readings[readingCount++] = {" not in client
    require(client, "attempt <= 3", "Remote sensor retry loop is missing")

    data_portal = ROOT / "firmware/station/assets/portal.html"
    portal_html = data_portal.read_text()
    for tab in ("dashboard", "settings", "gallery", "project"):
        require(portal_html, f'data-tab="{tab}"', f"Missing portal tab: {tab}")
    require(portal_html, "/api/status", "Portal status polling is missing")
    require(portal_html, "/api/action", "Portal control buttons are missing")
    require(portal_html, "sensorRows.slice(0,5)",
            "Phone preview must show local plus four remote sensors")
    assert (ROOT / "firmware/station/partitions.csv").is_file()
    assert (ROOT / "web/node-setup.js").is_file()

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
                assert manifest["version"] == "4.3.0"
                for part in manifest["builds"][0]["parts"]:
                    assert (dist / part["path"]).is_file(), part
        assert len(list((dist / "assets/gallery").glob("*.webp"))) == 10
        assert (dist / "node-setup.js").is_file()

    print(
        "Project validation passed",
        "(gallery generated)" if "--gallery-ready" in sys.argv else "",
    )


if __name__ == "__main__":
    check()
