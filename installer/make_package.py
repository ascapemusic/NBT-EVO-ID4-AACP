#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kordoff @ Cars Done
"""Collects what BUILDING.md builds into ../out/installer/package, the package that app.py installs.

    python make_package.py [FOLDER WITH daemon, carplay, wifi AND menu, normally ../out]"""
import hashlib
import json
import re
import shutil
import sys
import zipfile
from pathlib import Path

from headunit import FILES, load_package

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'app' / 'firmware'))
import make_pack

PACKAGE = HERE.parent / 'out' / 'installer' / 'package'


def make(built, package=PACKAGE):
    sources = {'NbtAad4/nbt-aad-id4': built / 'daemon' / 'nbt-aad',
               'NbtAad4/nbt-carplay': built / 'carplay' / 'nbt-carplay',
               'NbtAad4/nbt-wifi': built / 'wifi' / 'nbt-wifi',
               'NbtAad4/aa.sh': HERE.parent / 'app' / 'tools' / 'id4_test' / 'aa.sh'}
    files = {}
    for name in FILES:
        if name.endswith('/' + make_pack.NAME):
            files[name] = make_pack.pack()
            continue
        source = sources.get(name, built / 'menu' / name)
        if not source.is_file():
            raise SystemExit('Missing: %s. Build it first, see BUILDING.md.' % source)
        data = source.read_bytes()
        if name.endswith('.sh'):
            data = data.replace(b'\r\n', b'\n')             # the car's shell does not take Windows line ends
        elif name.endswith(('.so', '/nbt-aad-id4', '/nbt-carplay', '/nbt-wifi')):
            if data[:4] != b'\x7fELF' or data[18:20] != b'\x28\x00':
                raise SystemExit('Not a program for the head unit (ARM): %s' % source)
            # /home/builder/hudson is where QNX built its compiler
            if re.search(rb'[A-Za-z]:[/\\]Users[/\\]|/home/(?!builder/hudson/)\w|/mnt/[a-z]/', data):
                raise SystemExit('%s has a path of this PC in it.' % source)
        files[name] = data
    versions = set()                                        # the one that the car's About page shows
    for name in files:
        if name.endswith('_Texts.zip'):
            with zipfile.ZipFile(built / 'menu' / name) as texts:
                versions.update(re.findall(r'^12=Version: (.+?)\s*$', texts.read('en-UK.txt').decode('utf-8'), re.M))
    if len(versions) != 1:
        raise SystemExit('The two menu entries do not show one and the same version: %s' % sorted(versions))
    if package.exists():
        shutil.rmtree(package)
    for name, data in files.items():
        (package / name).parent.mkdir(parents=True, exist_ok=True)
        (package / name).write_bytes(data)
    listing = {'version': versions.pop(), 'files': {name: hashlib.sha256(data).hexdigest() for name, data in files.items()}}
    (package / 'package.json').write_text(json.dumps(listing, indent=2) + '\n', encoding='utf-8')
    return load_package(package)[0]


if __name__ == '__main__':
    print('Package %s: %s' % (make(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else HERE.parent / 'out'), PACKAGE))
