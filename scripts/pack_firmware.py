#!/usr/bin/env python3
"""Publish robust ESP Web Tools manifests for station and sensor node.

Each manifest writes the bootloader, partition table and application as separate
parts. ESP Web Tools shows one "Erase device" checkbox:

* unchecked: NVS settings and the station's LittleFS custom pictures survive;
* checked: the complete flash is erased before the same firmware is installed.

The ten default gallery pictures are embedded in the station application, so
both paths boot with the offline gallery available. A separate LittleFS image is
intentionally not flashed by the browser installer.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
WEB = ROOT / "web"
DIST = ROOT / "dist"
STATION = ROOT / "firmware/station/.pio/build/crowpanel_579"
NODE = ROOT / "firmware/sensor-node/.pio/build/esp32c3_supermini"
VERSION = "4.10.0"


def check_binary(path: pathlib.Path, kind: str, max_size: int | None = None) -> None:
    if not path.is_file() or path.stat().st_size == 0:
        raise SystemExit(f"Missing compiled {kind}: {path}")
    if max_size and path.stat().st_size > max_size:
        raise SystemExit(
            f"{kind} exceeds partition size: {path.stat().st_size} > {max_size}"
        )


def publish(source: pathlib.Path, device: str, role: str) -> str:
    raw = source.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    output = DIST / "firmware"
    output.mkdir(parents=True, exist_ok=True)
    destination = output / f"{device}-{role}-{digest[:12]}.bin"
    destination.write_bytes(raw)
    print(
        f"{destination.name}: {len(raw):,} bytes; SHA-256 {digest}",
        flush=True,
    )
    return "firmware/" + destination.name


def bundle(device: str, build: pathlib.Path, chip_family: str) -> None:
    bootloader = build / "bootloader.bin"
    partitions = build / "partitions.bin"
    application = build / "firmware.bin"

    check_binary(bootloader, f"{device} bootloader")
    check_binary(partitions, f"{device} partition table")
    check_binary(
        application,
        f"{device} application",
        3 * 1024 * 1024 if device == "station" else None,
    )

    if bootloader.read_bytes()[0] != 0xE9 or application.read_bytes()[0] != 0xE9:
        raise SystemExit(f"Invalid {device} ESP application or bootloader magic byte")
    if partitions.read_bytes()[:2] != b"\xaa\x50":
        raise SystemExit(f"Invalid {device} partition table signature")

    boot_path = publish(bootloader, device, "bootloader")
    partition_path = publish(partitions, device, "partitions")
    app_path = publish(application, device, "application")

    manifest = {
        "name": (
            "E-Paper Weather Station"
            if device == "station"
            else "E-Paper Weather Sensor Node"
        ),
        "version": VERSION,
        # The ESP Web Tools dialog owns the one erase checkbox. Keeping it
        # unchecked preserves NVS and LittleFS; selecting it performs a clean
        # install before writing the exact same boot components below.
        "new_install_prompt_erase": True,
        "new_install_improv_wait_time": 0,
        "builds": [
            {
                "chipFamily": chip_family,
                "improv": False,
                "parts": [
                    {"path": boot_path, "offset": 0x0000},
                    {"path": partition_path, "offset": 0x8000},
                    {"path": app_path, "offset": 0x10000},
                ],
            }
        ],
    }
    path = DIST / f"manifest-{device}.json"
    path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Validated {path.name}")


def main() -> None:
    # Retain this option for compatibility with the Cloudflare build command.
    parser = argparse.ArgumentParser()
    parser.add_argument("--python", default=sys.executable)
    parser.parse_args()

    if DIST.exists():
        shutil.rmtree(DIST)
    shutil.copytree(WEB, DIST)

    bundle("station", STATION, "ESP32-S3")
    bundle("node", NODE, "ESP32-C3")

    for file in DIST.rglob("*"):
        if file.is_file() and file.stat().st_size > 25 * 1024 * 1024:
            raise SystemExit(f"Static website asset too large: {file}")

    for manifest_path in DIST.glob("manifest-*.json"):
        document = json.loads(manifest_path.read_text())
        for build in document["builds"]:
            for item in build["parts"]:
                if not (DIST / item["path"]).exists():
                    raise SystemExit(
                        f"Manifest points to missing file: {item['path']}"
                    )


if __name__ == "__main__":
    main()
