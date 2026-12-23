"""Serial host check of the staged loader and matching fm1-base application gates."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import guard_loader as guard


def export(tree):
    for path, pins in [(guard.BASE, ['HEAD', 'HEAD:bsp']), (guard.BASE / 'bsp', ['HEAD'])]:
        actual = subprocess.check_output(['git', '-C', path, 'rev-parse', *pins], text=True)
        if actual.split() != [guard.BASE_PIN, guard.BSP_PIN][-len(pins):]:
            raise SystemExit(f'wrong pin: {path}')
    for name, oid in guard.BLOBS.items():
        dest = tree / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(guard.pinned(guard.BASE / name, oid).encode())


def refused(tree):
    try:
        guard.stage(tree)
    except ValueError:
        return
    raise SystemExit('unexpected stage acceptance')


def fixtures(tree):
    # Keep the BSP wire host, OTA parser, NOR model, range checks and package
    # generator. Replace its *fake* loader hooks with the staged ones down to
    # the fl_*_ram boundary; retain its progress and window instrumentation.
    model = guard.pinned(guard.BASE / 'bsp/tests/ldr_bounds_test.c',
                         'ea71d8e6cd7c21b26bd5fcc5e8bed82eba99a4a0')
    loader = (tree / guard.LOADER).read_text(encoding='utf-8')
    hooks = loader[loader.index('/* SPDX-', 1):loader.index('static void ldr_progress(')]
    (tree / 'bsp/loader/hooks.inc').write_text(hooks, encoding='utf-8')
    model = (model[:model.index('static int ldr_fread(')] + '#include "loader_driver.h"\n'
             '#include "../loader/hooks.inc"\n' + model[model.index('static void ldr_progress('):])
    tests = tree / 'bsp/tests'
    tests.mkdir()
    (tests / 'model.inc').write_text(model[:model.index('int main(void)')], encoding='utf-8')
    start = loader.index('        if (usb.ota_req) {', loader.index('void ldr_main(void)'))
    dispatch = loader[start:loader.index('\n    }\n}', start)]
    (tests / 'dispatch.inc').write_text(dispatch, encoding='utf-8')

    # Compile exact boot assignment, both OTA call sites and store API from
    # the verified files in a separate TU. Only the callees are spies.
    main = (tree / 'device/main_fm1.c').read_text(encoding='utf-8').splitlines()
    plat = (tree / 'device/plat_fm1.c').read_text(encoding='utf-8').splitlines()
    src = ['#include <stdint.h>', main[75], '#define FL_FAR(f) (f)',
           'static uint32_t part, flash_ok, updates, saves;',
           'static uint32_t fl_jedec_ram(void) { return part; }',
           'static void ota_session(void) { ++updates; }',
           'static int st_save(uint32_t o, const void *p, uint32_t n) { ++saves; return 0; }',
           plat[698], 'int app_gate(uint32_t input) {', 'part=input; updates=saves=0;',
           *main[1629:1631], *main[1469:1471], *main[1895:1897],
           'int rc=plat_store_save(0,0,0);',
           'if (!flash_ok && !updates && !saves && rc == -9) return 0;',
           'return flash_ok && updates == 2 && saves == 1 && !rc ? 1 : -1;', '}']
    (tree / 'app.c').write_text('\n'.join(src), encoding='utf-8')


def test(work):
    tree = work / 'amass20-loader-stage'
    export(tree)
    (tree / '.git').mkdir()
    refused(tree)
    (tree / '.git').rmdir()
    core = tree / guard.CORE
    source = core.read_bytes()
    core.write_bytes(source + b' ')
    refused(tree)
    guard.pinned(tree / guard.LOADER, guard.BLOBS[guard.LOADER])
    core.write_bytes(source)
    guard.stage(tree)
    refused(tree)
    fixtures(tree)
    exe = work / ('loader.exe' if os.name == 'nt' else 'loader')
    subprocess.run(['uv', 'run', '--no-project', '--with', 'ziglang==0.14.1', 'python',
                    '-m', 'ziglang', 'cc', '-std=c11', '-O2', '-UNDEBUG', '-Wall', '-Werror',
                    '-Wno-unused-function', '-DLDR_SLOT_SWITCH=1', '-Ibsp/chip', '-Idevice',
                    '-Ibsp/tests', '-I', ROOT / 'tests', 'app.c', ROOT / 'tests/loader.c',
                    '-o', exe], cwd=tree, check=True)
    subprocess.run([exe], cwd=tree, check=True, timeout=90)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='loader-') as tmp:
        test(Path(tmp).resolve())
