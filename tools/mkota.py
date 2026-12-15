#!/usr/bin/env python3
"""Intel HEX (sdcc) -> obraz OTA dla konwertera Z2M: JSON {version, size, crc, data(base64)}.

  tools/mkota.py build/trvfw.ihx                    # zakres = od najniższego adresu w pliku
  tools/mkota.py build/trvfw.ihx --base 0x9000      # tylko obszar aplikacji (bootloader poniżej)

Wersja z src/config.h (FW_VERSION_BYTE) albo --version 1.0.6. Luki wypełniane 0xFF, długość do pełnych 4 B
(bootloader programuje słowami).
"""
import argparse, base64, json, re, sys, zlib
from pathlib import Path


def read_ihx(path):
    mem, upper = {}, 0
    for n, line in enumerate(Path(path).read_text().splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if not line.startswith(':'):
            sys.exit(f'{path}:{n}: not Intel HEX')
        rec = bytes.fromhex(line[1:])
        if sum(rec) & 0xFF:
            sys.exit(f'{path}:{n}: bad checksum')
        cnt, addr, typ, data = rec[0], (rec[1] << 8) | rec[2], rec[3], rec[4:4 + rec[0]]
        if typ == 0:
            for i, b in enumerate(data):
                mem[upper + addr + i] = b
        elif typ == 4:
            upper = ((data[0] << 8) | data[1]) << 16
        elif typ == 1:
            break
    return mem


def config_version(root):
    txt = (root / 'src' / 'config.h').read_text()
    m = re.search(r'FW_VERSION_BYTE\s*\(\(\s*(\d+)u\s*<<\s*6\s*\)\s*\|\s*\(\s*(\d+)u\s*<<\s*4\s*\)\s*\|\s*(\d+)u\s*\)', txt)
    if not m:
        sys.exit('FW_VERSION_BYTE not found in src/config.h, use --version')
    return '.'.join(m.groups())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ihx')
    ap.add_argument('-o', '--out', help='default: <ihx>.ota.json')
    ap.add_argument('--base', type=lambda s: int(s, 0), help='first address of the image (default: lowest in file)')
    ap.add_argument('--end', type=lambda s: int(s, 0), default=0x10000, help='end of flash (exclusive)')
    ap.add_argument('--version', help='x.y.z (default: from src/config.h)')
    a = ap.parse_args()

    mem = {k: v for k, v in read_ihx(a.ihx).items() if k < a.end}
    base = a.base if a.base is not None else min(mem)
    if any(k < base for k in mem if k >= 0x8000):
        print(f'note: data below {base:#x} skipped (bootloader / other region)', file=sys.stderr)
    top = max(k for k in mem if k >= base) + 1
    top = (top + 3) & ~3
    img = bytes(mem.get(base + i, 0xFF) for i in range(top - base))
    ver = a.version or config_version(Path(__file__).resolve().parent.parent)
    out = Path(a.out) if a.out else Path(a.ihx).with_suffix('.ota.json')
    out.write_text(json.dumps({'version': ver, 'size': len(img), 'crc': zlib.crc32(img),
                               'base': base, 'data': base64.b64encode(img).decode()}))
    print(f'{out}: {len(img)} B from {base:#06x}, version {ver}, crc32 {zlib.crc32(img):#010x}')


if __name__ == '__main__':
    main()
