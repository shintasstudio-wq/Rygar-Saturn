#!/usr/bin/env python3
"""Validate the selected MAME set before extracting regions and indexed sheets."""
import argparse
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile
import zlib
from PIL import Image


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('zip', nargs='?', default='rygar.zip')
    ap.add_argument('--xml', default='reference/rygar.xml')
    ap.add_argument('--out', default='extracted')
    args = ap.parse_args()
    root = ET.parse(args.xml).getroot()
    machine = root.find("machine[@name='rygar']")
    if machine is None:
        raise SystemExit('Missing rygar machine in XML')
    regions, inventory = {}, []
    with zipfile.ZipFile(args.zip) as archive:
        for rom in machine.findall('rom'):
            name = rom.attrib['name']
            try:
                info = archive.getinfo(name)
            except KeyError:
                raise SystemExit(f'Missing required ROM: {name}') from None
            if info.file_size != int(rom.attrib['size']):
                raise SystemExit(f'ROM validation failed: {name} (size)')
            data = archive.read(name)
            crc = f'{zlib.crc32(data):08x}'
            sha1 = hashlib.sha1(data).hexdigest()
            if (len(data), crc, sha1) != (int(rom.attrib['size']), rom.attrib['crc'], rom.attrib['sha1']):
                raise SystemExit(f'ROM validation failed: {name}')
            region = rom.attrib['region']
            offset = int(rom.attrib['offset'], 16)
            regions.setdefault(region, bytearray())
            buf = regions[region]
            buf.extend(bytes(max(0, offset + len(data) - len(buf))))
            buf[offset:offset + len(data)] = data
            inventory.append(dict(name=name, region=region, offset=offset, size=len(data), crc32=crc, sha1=sha1))
        extras = sorted(set(archive.namelist()) - {r['name'] for r in inventory})
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    report = dict(set='rygar', description=machine.findtext('description'), mame=root.attrib.get('build'),
                  zip_sha256=hashlib.sha256(Path(args.zip).read_bytes()).hexdigest(), roms=inventory, unused_members=extras,
                  preview_palette='diagnostic grayscale, not arcade colors')
    # MAME declares maincpu as 0x20000 and soundcpu as 0x10000.
    for name, size in [('maincpu', 0x20000), ('soundcpu', 0x10000)]:
        regions[name].extend(bytes(size - len(regions[name])))
    for name, data in regions.items():
        (out / f'{name}.bin').write_bytes(data)
    for name in ['txtiles', 'sprites', 'fgtiles', 'bgtiles']:
        data = regions[name]
        side = 16 if name in ('fgtiles', 'bgtiles') else 8
        count = len(data) * 2 // (side * side)
        columns = 32
        sheet = Image.new('P', (columns * side, ((count + columns - 1) // columns) * side))
        sheet.putpalette([v for i in range(256) for v in (min(i, 15)*17,)*3])
        pixels = sheet.load()
        for tile in range(count):
            for y in range(side):
                for x in range(side):
                    # 16x16: row-major group of four consecutive 8x8 cells.
                    cell = (y // 8) * 2 + x // 8 if side == 16 else 0
                    p = tile * side * side + cell * 64 + (y % 8) * 8 + x % 8
                    value = (data[p // 2] >> (4 if p % 2 == 0 else 0)) & 15
                    pixels[(tile % columns)*side+x, (tile // columns)*side+y] = value
        sheet.save(out / f'{name}.png')
    (out / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f"Validated {len(inventory)} ROMs: {report['description']}; {len(extras)} alternate ROMs left unused")
    print(f'Extracted {len(regions)} regions and 4 diagnostic graphic sheets into {out}')


if __name__ == '__main__':
    main()
