"""Apply the AMASS-20 JEDEC overlay only to an exported, disposable fm1-base tree."""
import argparse
import hashlib
import os
from pathlib import Path
from tempfile import NamedTemporaryFile

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / 'build/fm1-base'
BASE_PIN = 'f5a9d4f89765a285c2d32b9acdf99bae33dc76ec'
BSP_PIN = '3b42718c7987da38df2fa1f74c78d764a286e0ab'
LOADER = 'bsp/loader/loader.c'
CORE = 'bsp/loader/ldr_core.c'
# Git blob IDs at the two pins. A gitlink/HEAD alone doesn't check worktree bytes;
# staging needs neither .git metadata nor a Git write operation.
BLOBS = {
    'tools/build.py': '59cbd3c6136d8b7252c92578c144af19c9c804e5',
    'device/fm1_flash_ok.h': 'dbde57be2e58e305add9a10974500c2d3fbf78e4',
    'device/main_fm1.c': 'c6c1c63573d28023e01ef2933be3866c7a57fee3',
    'device/plat_fm1.c': '96ab07301d9d02dd7995be10004a540a84be9b2f',
    'device/unity.c': '24c2178f2b88d3511589e3a65d67bea8ebe1a4f9',
    LOADER: 'd03e7d122a16b63d7cb4adbef6a1db445e05afe0',
    CORE: '34cc59915da3081d193f6df4df94083e00239519',
    'bsp/loader/ldr_screen.c': '8175e8d8e998e014d324b631ca4ec3a0d400e98d',
    'bsp/loader/ldr_range.h': '047c9e92b5bba81e310bc0a43c14d76532d8f362',
    'bsp/loader/loader.ld': '59169c65b695df31b03f49e3633f91782de752a3',
    'bsp/loader/crt0_ldr.S': '2b82a59e7287106c5140f143bc08874aef8960fb',
    'bsp/chip/ota.c': '121b677a81324be3a01b3a7fc7781a9d137b5dd8',
    'bsp/chip/fm1_flash.h': 'f07740fc630d2dbb5e2f447333dc455ba887021d',
    'bsp/chip/fm1_flash_policy.h': 'f061e668145535e01e1e84a45d97610f59e3ccf0',
    'bsp/chip/fm1_flash_access.h': '6b7a8deac6af76a97f384d4966543e00ec6ce6f2',
    'bsp/chip/fm1_flash_wait.h': '447f8c8fceb67cd474794c5ca0888cd1c58249fb',
}


def pinned(path, oid):
    data = path.read_bytes().replace(b'\r\n', b'\n')
    blob = b'blob %d\0' % len(data) + data
    if hashlib.sha1(blob).hexdigest() != oid:
        raise ValueError(f'not the pinned source: {path}')
    return data.decode('utf-8')


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f'non-unique or missing anchor: {old}')
    return text.replace(old, new)


def overlay(loader, core):
    guard = (ROOT / 'platform/loader/guard.h').read_text(encoding='utf-8')
    anchor = '/* ---- ldr_core.c hooks:'
    loader = once(loader, anchor, guard + '\n' + anchor)
    for call in ('return fl_erase4k_ram(', 'return fl_prog_ram(', 'int rc = fl_erase4k_begin_ram('):
        loader = once(loader, '    ' + call,
                      '    if (!ldr_flash_known())\n        return -1;\n    ' + call)
    # Keep USB and the watchdog alive. Don't let the idle/lost-cable text
    # replace the fault or display DONE after an optional/cleanup write failed.
    anchor = '            if (ldr_session() == 0) {'
    loader = once(loader, anchor, '''            if (ldr_blocked)
                continue;
            int rc = ldr_session();
            if (ldr_blocked) {
                scr_state = 3;
                scr_lines("STOPPED", "FLASH ID ERROR", 1);
                continue;
            }
            if (rc == 0) {''')

    # ldr_head is shared by classic, fast and fast->classic fallback. Both
    # optional resource paths ignore driver errors, so recheck before success.
    for anchor in ('    *want = ~0u;', '    for (i = 0; i < 4u; i++)\n        if (!ota_read(0xF0000000u, b, 8))'):
        core = once(core, anchor, '    if (!ldr_flash_known())\n        return -50;\n' + anchor)
    # The upstream record-kill fallback can itself erase. Stop the scan on
    # rejection; every mutation (including that fallback) is guarded above.
    core = once(core, '    return 0;\n}\n\nstatic uint8_t ldr_hdr',
                '    return ldr_blocked ? -50 : 0;\n}\n\nstatic uint8_t ldr_hdr')
    core = once(core, '        if (ldr_fread(s - 0x100u, r, 80))',
                '        if (ldr_blocked || ldr_fread(s - 0x100u, r, 80))')
    return {CORE: core, LOADER: loader}


def stage(tree):
    tree = tree.absolute()
    if (tree.name != 'amass20-loader-stage' or tree.resolve() != tree or
            tree.is_relative_to(BASE.resolve()) or any((d / '.git').exists() for d in (tree, tree / 'bsp'))):
        raise ValueError('expected a dedicated amass20-loader-stage export without Git metadata')
    sources = {}
    for name, oid in BLOBS.items():
        path = tree / name
        if path.resolve(strict=True) != path or not path.is_file() or path.stat().st_nlink != 1:
            raise ValueError(f'expected independent regular file: {path}')
        sources[name] = pinned(path, oid)
    # Preflight both before changing either. Core first: won't compile without
    # the guard. On any failure discard the entire disposable export.
    for name, text in overlay(sources[LOADER], sources[CORE]).items():
        path = tree / name
        with NamedTemporaryFile(dir=path.parent, delete=False) as out:
            out.write(text.encode('utf-8'))
        os.replace(out.name, path)
        print(hashlib.sha256(path.read_bytes()).hexdigest(), name)
    print('Development source only. Loader identity and Hub resume unresolved; do not install.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True, metavar='PATH/amass20-loader-stage')
    try:
        stage(parser.parse_args().stage)
    except (OSError, ValueError) as error:
        parser.error(str(error))
