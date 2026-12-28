#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kordoff @ Cars Done
"""Makes the download for an installation by hand, from the package of make_package.py (run that first):
../out/installer/NBT-Evo-ID4-<version>-manual.zip"""
import sys
import zipfile
from pathlib import Path

from headunit import FOLDERS, MARKER, is_program, load_package
from make_package import PACKAGE

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = ('menu.sh', 'aa.sh')              # menu.sh takes aa.sh from its own folder
TEXTS = ('LICENSE.md', 'LICENSE-GPL-3.0.txt', 'GPL-PERMISSIONS.md', 'NOTICE.md', 'THIRD-PARTY-LICENSES.txt')


def make(package=PACKAGE, folder=None):
    version, files = load_package(package)
    top = 'NBT-Evo-ID4-%s-manual' % version.replace(' ', '-')
    content = dict(files)
    content['NbtAad4/VERSION'] = (version + '\n').encode()
    content.update(('%s/%s' % (name, MARKER), b'nbt-aad\n') for name in FOLDERS)
    for source in [ROOT / 'app' / 'tools' / 'id4_test' / name for name in SCRIPTS] + [ROOT / name for name in TEXTS]:
        content[source.name] = source.read_bytes().replace(b'\r\n', b'\n')
    content['README.txt'] = (ROOT / 'installer' / 'manual.txt').read_bytes().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    target = (folder or package.parent) / (top + '.zip')
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as archive:
        for name in sorted(content):
            entry = zipfile.ZipInfo('%s/%s' % (top, name), (2026, 1, 1, 0, 0, 0))      # always the same: the same files, the same zip
            entry.compress_type, entry.create_system = zipfile.ZIP_DEFLATED, 3
            entry.external_attr = (0o100755 if is_program(name) or name.endswith('.sh') else 0o100644) << 16
            archive.writestr(entry, content[name])
    return target


if __name__ == '__main__':
    if not (PACKAGE / 'package.json').is_file():
        sys.exit('No package yet: run make_package.py first')
    print(make())
