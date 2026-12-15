#!/usr/bin/env python3
"""Bootloader (0x8000–0x8FFF) + aplikacja (0x9000–) -> jeden .ihx do SWIM, z przekierowaniem przerwań.

  tools/mkfull.py build/boot/boot.ihx build/app/trvfw-app.ihx -o build/trvfw.ihx

Wektory 1..31 bootloadera (0x8004–0x807F) dostają INT 0x9000+4n — bootloader nie używa przerwań, a aplikacja
ma swoją tablicę na 0x9000. Obie tablice muszą być pełne (0x80 B: zaślepka __interrupt(29) w obu programach).
"""
import argparse, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mkota import read_ihx  # noqa: E402

BOOT, APP, END = 0x8000, 0x9000, 0x10000


def check_table(mem, base, name):
    for k in range(32):
        if mem.get(base + 4 * k) != 0x82:
            sys.exit(f'{name}: vector {k} at {base + 4 * k:#06x} is not INT (0x82) — table not full?')


def write_ihx(mem, path):
    lines, addrs = [], sorted(mem)
    i = 0
    while i < len(addrs):
        a = addrs[i]
        chunk = [mem[a]]
        while i + len(chunk) < len(addrs) and addrs[i + len(chunk)] == a + len(chunk) and len(chunk) < 32:
            chunk.append(mem[a + len(chunk)])
        rec = [len(chunk), (a >> 8) & 0xFF, a & 0xFF, 0] + chunk
        lines.append(':' + ''.join(f'{b:02X}' for b in rec) + f'{(-sum(rec)) & 0xFF:02X}')
        i += len(chunk)
    lines.append(':00000001FF')
    Path(path).write_text('\n'.join(lines) + '\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('boot')
    ap.add_argument('app')
    ap.add_argument('-o', '--out', required=True)
    a = ap.parse_args()

    boot, app = read_ihx(a.boot), read_ihx(a.app)
    if min(boot) < BOOT or max(boot) >= APP:
        sys.exit(f'bootloader outside {BOOT:#x}–{APP - 1:#x}: {min(boot):#x}–{max(boot):#x}')
    if min(app) < APP or max(app) >= END:
        sys.exit(f'application outside {APP:#x}–{END - 1:#x}: {min(app):#x}–{max(app):#x}')
    check_table(boot, BOOT, 'bootloader')
    check_table(app, APP, 'application')
    for k in range(1, 32):
        t = APP + 4 * k
        boot.update({BOOT + 4 * k: 0x82, BOOT + 4 * k + 1: 0x00, BOOT + 4 * k + 2: t >> 8, BOOT + 4 * k + 3: t & 0xFF})
    write_ihx({**boot, **app}, a.out)
    print(f'{a.out}: bootloader {max(boot) - BOOT + 1} B (limit {APP - BOOT}), '
          f'application {max(app) - APP + 1} B (limit {END - APP})')


if __name__ == '__main__':
    main()
