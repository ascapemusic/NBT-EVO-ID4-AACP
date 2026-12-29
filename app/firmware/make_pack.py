#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kordoff @ Cars Done
"""Puts the adapters' firmware files of the folder wifi into one file, wifi-firmware.pack: fewer files on the head unit.

    python make_pack.py FOLDER          writes FOLDER/wifi-firmware.pack

The files follow each other unchanged, in the order of the table FIRMWARE in ../src/wifi/nbt_wifi.c, those with a 1 at the end.
nbt-wifi finds each one by the sizes in that table and compares its SHA-256."""
import hashlib
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
NAME = 'wifi-firmware.pack'
ROW = re.compile(r'\{\d+, "[^"]+", "([^"]+)", (\d+)u, "([0-9a-f]{64})", ([01])\}')


def pack():
    source = (HERE.parent / 'src' / 'wifi' / 'nbt_wifi.c').read_text(encoding='utf-8')
    rows = ROW.findall(source[source.index('} FIRMWARE[] = {'):].split('};', 1)[0] + '}')
    names, parts = [], []
    for name, size, digest, packed in rows:
        if packed == '1':
            data = (HERE / 'wifi' / name).read_bytes()
            if len(data) != int(size) or hashlib.sha256(data).hexdigest() != digest:
                raise SystemExit('Not the file that nbt_wifi.c expects: ' + name)
            names.append(name)
            parts.append(data)
    if sorted(names) != sorted(path.name for path in (HERE / 'wifi').iterdir()):
        raise SystemExit('The folder wifi and the table in nbt_wifi.c do not have the same files.')
    return b''.join(parts)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    Path(sys.argv[1]).mkdir(parents=True, exist_ok=True)
    (Path(sys.argv[1]) / NAME).write_bytes(pack())
