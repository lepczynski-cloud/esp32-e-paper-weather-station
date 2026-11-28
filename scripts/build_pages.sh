#!/usr/bin/env bash
# Cloudflare Pages builds both firmware images and the public site on git push.
# GitHub stores the code only. No GitHub Actions, Wrangler config or deploy key.
set -Eeuo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

PYTHON_BIN="${PYTHON_BIN:-python3}"
PIO="${PIO:-}"
if [[ -z "$PIO" ]]; then
  if command -v pio >/dev/null 2>&1; then
    PIO="$(command -v pio)"
  else
    VENV="${TMPDIR:-/tmp}/epaper-weather-build-env"
    if [[ ! -x "$VENV/bin/pio" ]]; then
      "$PYTHON_BIN" -m venv "$VENV"
      "$VENV/bin/pip" install --disable-pip-version-check 'platformio==6.1.18' 'esptool==4.8.1'
    fi
    PIO="$VENV/bin/pio"
    PYTHON_BIN="$VENV/bin/python"
  fi
fi
if ! "$PYTHON_BIN" -c 'import esptool' >/dev/null 2>&1; then
  "$PYTHON_BIN" -m pip install --disable-pip-version-check 'esptool==4.8.1'
fi
if ! "$PYTHON_BIN" -c 'from PIL import Image' >/dev/null 2>&1; then
  "$PYTHON_BIN" -m pip install --disable-pip-version-check 'Pillow==11.3.0'
fi

# Free-use source photos are downloaded during Cloudflare builds and transformed
# to fixed-size, high contrast monochrome EPD1 and website preview files.
"$PYTHON_BIN" scripts/prepare_gallery.py
"$PYTHON_BIN" scripts/embed_station_assets.py
"$PYTHON_BIN" scripts/validate_project.py --gallery-ready

"$PIO" run -d firmware/station -e crowpanel_579
"$PIO" run -d firmware/station -e crowpanel_579 -t buildfs
"$PIO" run -d firmware/sensor-node -e esp32c3_supermini
"$PYTHON_BIN" scripts/pack_firmware.py --python "$PYTHON_BIN"
"$PYTHON_BIN" scripts/validate_project.py --bundled

echo 'Cloudflare Pages output: dist/ (2 firmware projects, 4 installers, 10 photo previews)'
