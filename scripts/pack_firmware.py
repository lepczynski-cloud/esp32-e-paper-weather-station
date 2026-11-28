#!/usr/bin/env python3
"""Validate and bundle ESP32-S3/C3 factory and app-only binaries for ESP Web Tools."""
import argparse, hashlib, json, pathlib, shutil, subprocess, sys

ROOT=pathlib.Path(__file__).resolve().parents[1]
WEB=ROOT/'web'
DIST=ROOT/'dist'

STATION=ROOT/'firmware/station/.pio/build/crowpanel_579'
NODE=ROOT/'firmware/sensor-node/.pio/build/esp32c3_supermini'


def check_binary(path, kind, max_size=None):
    if not path.is_file() or path.stat().st_size == 0:
        raise SystemExit(f'Missing compiled {kind}: {path}')
    if max_size and path.stat().st_size > max_size:
        raise SystemExit(f'{kind} exceeds partition size: {path.stat().st_size} > {max_size}')


def execute(arguments):
    print('+',' '.join(map(str,arguments)))
    subprocess.run(list(map(str,arguments)),check=True)


def bundle(name, build, chip, flash_size, fs=None, version='4.4.0', python=sys.executable):
    boot=build/'bootloader.bin'
    part=build/'partitions.bin'
    app=build/'firmware.bin'
    check_binary(boot,'bootloader')
    check_binary(part,'partitions')
    check_binary(app,'application',3*1024*1024 if name=='station' else None)
    if app.read_bytes()[0] != 0xe9 or boot.read_bytes()[0] != 0xe9:
        raise SystemExit('Invalid ESP application or bootloader magic byte')
    if part.read_bytes()[:2] != b'\xaa\x50':
        raise SystemExit('Invalid partition table signature')
    args=[python,'-m','esptool','--chip',chip,'merge_bin','--flash_mode','dio',
          '--flash_freq','40m','--flash_size',flash_size]
    output=DIST/'firmware'
    output.mkdir(parents=True,exist_ok=True)
    merged=output/f'{name}-factory.bin'
    parts=[(0,boot),(0x8000,part),(0x10000,app)]
    if fs:
        check_binary(fs,'LittleFS image',0x4F0000)
        parts.append((0x310000,fs))
    command=args+['-o',merged]
    for offset,filename in parts:
        command.extend([hex(offset),filename])
    execute(command)
    target_bytes=8*1024*1024 if name=='station' else 4*1024*1024
    if merged.stat().st_size>target_bytes:
        raise SystemExit('Merged firmware is larger than the target flash')
    def publish(source,suffix):
        raw=source.read_bytes()
        digest=hashlib.sha256(raw).hexdigest()[:12]
        dest=output/f'{name}-{suffix}-{digest}.bin'
        dest.write_bytes(raw)
        print(f'{dest.name}: {len(raw):,} bytes; SHA-256 {hashlib.sha256(raw).hexdigest()}')
        return 'firmware/'+dest.name
    factory=publish(merged,'factory')
    update=publish(app,'update')
    merged.unlink()
    for mode,source,offset in [('factory',factory,0),('update',update,0x10000)]:
        manifest={
            'name':f'E-Paper Weather {"Station" if name=="station" else "Sensor Node"} {version}',
            'version':version,
            'new_install_prompt_erase':mode=='factory',
            'builds':[{'chipFamily':'ESP32-S3' if name=='station' else 'ESP32-C3',
                       'improv':False,
                       'parts':[{'path':source,'offset':offset}]}]
        }
        path=DIST/f'manifest-{name}-{mode}.json'
        path.write_text(json.dumps(manifest,indent=2)+'\n')
        assert (DIST/source).is_file()
        print(f'Validated {path.name}')


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--python',default=sys.executable)
    args=parser.parse_args()
    if DIST.exists():shutil.rmtree(DIST)
    shutil.copytree(WEB,DIST)
    bundle('station',STATION,'esp32s3','8MB',
           fs=STATION/'littlefs.bin',python=args.python)
    bundle('node',NODE,'esp32c3','4MB',python=args.python)
    for file in DIST.rglob('*'):
        if file.is_file() and file.stat().st_size>25*1024*1024:
            raise SystemExit(f'Static website asset too large: {file}')
    for manifest in DIST.glob('manifest-*.json'):
        document=json.loads(manifest.read_text())
        for build in document['builds']:
            for item in build['parts']:
                if not (DIST/item['path']).exists():
                    raise SystemExit(f'Manifest points to missing file: {item["path"]}')

if __name__=='__main__':main()
