"""Prepare the two release assets from a verified build. No upload or device I/O."""
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import zipfile

import baseline

ROOT = Path(__file__).resolve().parents[1]
MODIFIED = ('device/main_fm1.c', 'device/panel.c', 'device/storage.c',
            'bsp/chip/ota.c', 'bsp/loader/loader.c', 'bsp/loader/ldr_core.c')
NOTICES = ('LICENSE', 'THIRD_PARTY.md', 'licensing-notices/Apache-2.0.txt',
           'licensing-notices/Barlow-OFL.txt', 'licensing-notices/felucca-bsp-NOTICE.txt',
           'licensing-notices/fm1-base-NOTICE.txt')


def plan(data, ref):
    tag, digest = data['tag'], data['sha256']
    if not re.fullmatch(r'v(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){1,2}', tag):
        raise ValueError('Expected vX.Y or vX.Y.Z')
    if not re.fullmatch(r'[0-9a-f]{64}', digest):
        raise ValueError('Expected an approved firmware SHA-256')
    if ref not in ('refs/heads/main', 'refs/tags/'+tag):
        raise ValueError('Tag does not match release.json')
    return tag, digest


def verify(data, expected):
    actual = hashlib.sha256(data).hexdigest()
    if actual != expected:
        raise ValueError(f'Firmware differs from reviewed bytes: {actual} != {expected}')


def stage(tree, package, commit, dest):
    tag, digest = plan(json.loads((ROOT/'release.json').read_text()), os.environ['GITHUB_REF'])
    if commit != os.environ['GITHUB_SHA']:
        raise ValueError('Checkout differs from workflow source')
    verify(package, digest)
    files = {name: baseline.git(ROOT, 'show', f'{commit}:{name}') for name in NOTICES}
    for path in MODIFIED:
        files['fm1-base/'+path] = (tree/path).read_bytes()
    files['fm1-base/bsp/loader/guard.h'] = baseline.git(ROOT, 'show', f'{commit}:platform/loader/guard.h')
    files['SOURCE.txt'] = (f'AMASS-20 {tag} for M-VAVE FM-1\n'
                           f'https://github.com/krachmaninoff/amass-20/tree/{commit}\n'
                           'Modified platform files under MPL-2.0; see THIRD_PARTY.md.\n').encode()
    dest.mkdir(exist_ok=False)
    stem = f'AMASS-20-{tag}'
    with zipfile.ZipFile(dest/(stem+'-notices.zip'), 'x') as out:
        for name, data in sorted(files.items()):
            if not data:
                raise ValueError(f'Empty notice or source: {name}')
            out.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED)
    (dest/(stem+'.fwsc')).write_bytes(package)


def check_assets(dest, tag, digest):
    stem = f'AMASS-20-{tag}'
    fw, notices = dest/(stem+'.fwsc'), dest/(stem+'-notices.zip')
    if set(dest.iterdir()) != {fw, notices} or fw.is_symlink() or notices.is_symlink():
        raise ValueError('Unexpected release asset set')
    verify(fw.read_bytes(), digest)
    with zipfile.ZipFile(notices) as z:
        expected = {*NOTICES, 'SOURCE.txt', 'fm1-base/bsp/loader/guard.h',
                    *('fm1-base/'+path for path in MODIFIED)}
        if set(z.namelist()) != expected or len(z.namelist()) != len(expected) or z.testzip():
            raise ValueError('Invalid notices archive')
    print(f'Validated {fw.name} {digest} and {notices.name}')


if __name__ == '__main__':
    tag, digest = plan(json.loads((ROOT/'release.json').read_text()), os.environ['GITHUB_REF'])
    if sys.argv[1:] == ['--check']:
        check_assets(baseline.BUILD/'release', tag, digest)
    elif len(sys.argv) == 1:
        print(tag)
    else:
        raise SystemExit('usage: release.py [--check]')
