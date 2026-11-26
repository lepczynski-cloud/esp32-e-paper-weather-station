#!/usr/bin/env python3
"""Offline project/asset checks, run from Cloudflare build or locally."""
import json
import pathlib
import struct
import sys
ROOT = pathlib.Path(__file__).resolve().parents[1]


def check():
    assert not (ROOT/'.github/workflows').exists(), 'GitHub Actions must not be used'
    assert (ROOT/'scripts/build_pages.sh').exists()
    node = (ROOT/'firmware/sensor-node/src/main.cpp').read_text()
    assert 'WiFi.softAP' not in node and 'WiFi.mode(WIFI_AP)' not in node
    assert 'WiFi.config(' in node and 'pollSerial()' in node
    assert 'server.on("/api/config"' not in node
    assert 'WiFi.reconnect()' in node and 'loadConfig()' in node
    station = (ROOT/'firmware/station/src/main.cpp').read_text()
    assert 'kHoldApMs = 2500' in station and 'showInfo' in station
    assert 'Button buttons[] = {Button(' in station and 'explicit Button(uint8_t gpio)' in station
    ui = (ROOT/'firmware/station/src/display_ui.cpp').read_text()
    assert 'printMissingReading' in ui and 'renderInfo(' in ui
    assert 'GH CACHE' not in ui and 'LIVE' not in ui
    client = (ROOT/'firmware/station/src/node_client.cpp').read_text()
    assert 'void appendSensor(' in client and client.count('appendSensor(shortName(') == 4
    assert 'readings[readingCount++] = {' not in client and 'attempt <= 3' in client
    assert (ROOT/'firmware/station/data/portal.html').exists()
    assert (ROOT/'firmware/station/partitions.csv').exists()
    assert (ROOT/'web/node-setup.js').exists()
    assert 'setInsecure(' not in '\n'.join(p.read_text() for p in (ROOT/'firmware/station/src').glob('*.cpp'))
    station_ini = (ROOT/'firmware/station/platformio.ini').read_text()
    node_ini = (ROOT/'firmware/sensor-node/platformio.ini').read_text()
    assert 'esp32-s3-devkitc-1' in station_ini and '8MB' in station_ini
    assert 'esp32-c3-devkitm-1' in node_ini
    sources = json.loads((ROOT/'assets/gallery_sources.json').read_text())
    assert len(sources) == 10 and len({it['name'] for it in sources}) == 10
    assert all(it['page'].startswith('https://unsplash.com/photos/') and it['image'].startswith('https://images.unsplash.com/') for it in sources)
    assert (ROOT/'PHOTO_CREDITS.md').exists()
    if '--gallery-ready' in sys.argv or '--bundled' in sys.argv:
        device = ROOT/'firmware/station/data/gallery'
        web = ROOT/'web/assets/gallery'
        images=list(device.glob('*.epd'))
        assert len(images) == 10, 'Ten real photo EPD files required'
        for it in sources:
            file = device / (it['name'] + '.epd')
            raw = file.read_bytes()
            assert len(raw) == 26936 and raw[:8] == b'EPD1' + struct.pack('<HH', 792, 272)
            assert (web / (it['name']+'.webp')).is_file()
        assert len(json.loads((ROOT/'web/gallery.json').read_text())) == 10
    if '--bundled' in sys.argv:
        dist=ROOT/'dist'
        assert dist.exists()
        for device in ('station', 'node'):
            for mode in ('factory','update'):
                path = dist / f'manifest-{device}-{mode}.json'
                assert path.is_file(), path
                manifest=json.loads(path.read_text())
                for part in manifest['builds'][0]['parts']:
                    assert (dist/part['path']).is_file(), part
        assert len(list((dist/'assets/gallery').glob('*.webp'))) == 10
        assert (dist/'node-setup.js').exists()
    print('Project validation passed', '(gallery generated)' if '--gallery-ready' in sys.argv else '')

if __name__ == '__main__': check()
