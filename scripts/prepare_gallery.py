#!/usr/bin/env python3
"""Create 1-bit 792x272 gallery assets from reviewed free-use photos.

The machine-readable inventory may contain Unsplash-licensed or public-domain
images. Source files are not committed to Git. They are converted at build time
to tightly cropped, high-contrast, 1-bit dithered EPD1 frames and matching
preview files. Missing sources stop the build instead of being substituted.
"""
from __future__ import annotations
import argparse
import io
import json
import pathlib
import struct
import sys
import time
import urllib.error
import urllib.request

from PIL import Image, ImageEnhance, ImageOps, ImageFilter

ROOT = pathlib.Path(__file__).resolve().parents[1]
PHOTO_FILE = ROOT / 'assets' / 'gallery_sources.json'
DEVICE = ROOT / 'firmware' / 'station' / 'data' / 'gallery'
WEB = ROOT / 'web' / 'assets' / 'gallery'
WIDTH, HEIGHT = 792, 272
EXPECTED_BYTES = WIDTH * HEIGHT // 8


def fetch(url: str) -> bytes:
    if 'images.unsplash.com' in url:
        separator = '&' if '?' in url else '?'
        url = url + separator + 'w=1700&h=720&fit=crop&auto=format&fm=jpg&q=88'
    last_error = None
    for attempt in range(4):
        try:
            request = urllib.request.Request(
                url, headers={'User-Agent': 'ESP32-Weather-Station-gallery-build/1.0 (+https://github.com/lepczynski-cloud/esp32-e-paper-weather-station)', 'Accept': 'image/jpeg,image/*;q=0.8'})
            with urllib.request.urlopen(request, timeout=35) as response:
                content_type = response.headers.get('Content-Type', '')
                if not content_type.startswith('image/'):
                    raise ValueError(f'Expected image, received {content_type}')
                data = response.read(12 * 1024 * 1024 + 1)
                if not 2048 < len(data) < 12 * 1024 * 1024:
                    raise ValueError(f'Unexpected image size: {len(data)} bytes')
                return data
        except (OSError, ValueError, urllib.error.URLError) as err:
            last_error = err
            if attempt < 3:
                time.sleep(2 ** attempt)
    raise RuntimeError(f'Could not download {url}: {last_error}')


def convert(image: Image.Image, contrast: float = 1.65) -> Image.Image:
    # Full-width crop first, so a source photo never gets distorted.
    image = ImageOps.fit(image.convert('RGB'), (WIDTH, HEIGHT),
                         method=Image.Resampling.LANCZOS, centering=(0.5, 0.46))
    gray = ImageOps.autocontrast(ImageOps.grayscale(image), cutoff=1.5)
    gray = ImageEnhance.Contrast(gray).enhance(contrast)
    gray = ImageEnhance.Sharpness(gray).enhance(1.45)
    return gray.convert('1', dither=Image.Dither.FLOYDSTEINBERG)


def pack(image: Image.Image) -> bytes:
    # Pillow's mode 1 uses MSB-first, matching GFX drawBitmap() pixel order.
    data = image.tobytes()
    assert len(data) == EXPECTED_BYTES
    return b'EPD1' + struct.pack('<HH', WIDTH, HEIGHT) + bytes(b ^ 0xff for b in data)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--test-image', help='Offline self-test with a local source image; does not populate the gallery')
    args = parser.parse_args()
    if args.test_image:
        test = convert(Image.open(args.test_image))
        frame = pack(test)
        assert frame[:8] == b'EPD1' + struct.pack('<HH', WIDTH, HEIGHT)
        assert len(frame) == EXPECTED_BYTES + 8
        print('Gallery photo-to-EPD1 conversion: OK')
        return
    sources = json.loads(PHOTO_FILE.read_text())
    if len(sources) != 10 or len({s['name'] for s in sources}) != 10:
        raise SystemExit('Expected ten unique gallery photographs')
    DEVICE.mkdir(parents=True, exist_ok=True)
    WEB.mkdir(parents=True, exist_ok=True)
    for path in list(DEVICE.glob('*.epd')) + list(WEB.glob('*.webp')):
        path.unlink()
    for idx, item in enumerate(sources, start=1):
        print(f'[{idx}/{len(sources)}] {item["title"]} by {item["author"]}', flush=True)
        try:
            original = Image.open(io.BytesIO(fetch(item['image'])))
            mono = convert(original)
            frame = pack(mono)
            assert len(frame) == EXPECTED_BYTES + 8
            (DEVICE / (item['name'] + '.epd')).write_bytes(frame)
            mono.convert('RGB').save(WEB / (item['name'] + '.webp'), 'WEBP', quality=92, method=6)
        except Exception as exc:
            raise SystemExit(f'Could not prepare {item["name"]}. Source: {item["page"]}\nError: {exc}') from exc
        time.sleep(.35)
    (WEB.parent.parent / 'gallery.json').write_text(json.dumps([
        {'name': item['name'], 'title': item['title'], 'author': item['author'], 'page': item['page'],
         'license': item.get('license', 'Source license'),
         'preview': 'assets/gallery/' + item['name'] + '.webp'} for item in sources], indent=2) + '\n')
    print('Gallery ready: 10 photographs, each 792x272 monochrome')

if __name__ == '__main__':
    main()
