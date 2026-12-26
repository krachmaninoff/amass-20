"""AMASS-20 simulator, link check and verified local development package."""
import argparse
import importlib.util
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
import baseline
import guard_loader
import guard_store
import verify_fwsc

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT / 'platform/runtime'
TEST_ID = 'LINK-ONLY'
DEV_ID = 'FM-1_43000'


def stage(tree, adapter, package=False):
    baseline.export(tree)
    guard_loader.stage(tree)
    guard_store.stage(tree)
    # Keep both startup key checks and the 400 ms deadline. Draw during the
    # existing wait, in the main thread, only in the pinned private export.
    name = 'device/main_fm1.c'
    path = tree / name
    main = guard_loader.pinned(path, guard_loader.BLOBS[name])
    main = guard_loader.once(main, '    fm1_delay_ms(400);',
                             '    am_boot_wait(400u); /* AMASS-20: animate during settling */')
    path.write_text(main, encoding='utf-8', newline='\n')
    if not package:
        loader = tree / guard_loader.LOADER
        text = guard_loader.once(loader.read_text(encoding='utf-8'),
                                 '#define FELUCCA_ID "ota-FM-1_900"',
                                 f'#define FELUCCA_ID "{TEST_ID}"')
        loader.write_text(text, encoding='utf-8', newline='\n')
    app = tree / 'amass20'
    app.mkdir()
    # Upstream requires a URL even when no reader vocabulary is published.
    (app / 'words.tsv').write_text('# url: https://amass20.invalid/words/\n')
    for name in ('app.h', 'app.c'):
        shutil.copyfile(adapter / name, app / name)
    for folder in (ROOT / 'src', RUNTIME):
        dest = app / folder.name
        dest.mkdir()
        for path in folder.glob('*.[ch]'):
            shutil.copyfile(path, dest / path.name)
    return app


def check_elf(path):
    data = path.read_bytes()
    if TEST_ID.encode() not in data or re.search(rb'FM-1_[0-9]+', data):
        raise SystemExit(f'Expected link-only identifier, no numeric ID: {path}')
    baseline.verify(path)


def loader_link(b):
    # Pinned build_loader() through ld only. Do not construct an OTA record.
    src = b.BSP / 'loader'
    out = b.LDR
    out.mkdir(parents=True)
    flags = [*b.CFLAGS, *b.inc(b.BSP / 'chip', b.BSP / 'boards/fm1'), '-DLDR_SLOT_SWITCH=1']
    b.tc('cc', '-c', src / 'crt0_ldr.S', '-o', out / 'crt0_ldr.o')
    b.tc('cc', *flags, '-c', src / 'loader.c', '-o', out / 'loader.o')
    b.tc('pi32v2/bin/ld', '--gc-sections', '-e', '_start', '-T', src / 'loader.ld',
         out / 'crt0_ldr.o', out / 'loader.o', '-o', out / 'loader.elf')
    check_elf(out / 'loader.elf')


def source_label(app, tree):
    """fm1-base build_id with the original Windows path order and separators."""
    digest = hashlib.sha1()
    for folder in (app, tree/'device', tree/'include', tree/'bsp/chip'):
        for path in sorted(folder.rglob('*'), key=PureWindowsPath):
            rel = path.relative_to(folder)
            if path.suffix in ('.c', '.h', '.S', '.toml', '.ld') and 'build' not in rel.parts:
                digest.update(str(PureWindowsPath(rel)).encode())
                digest.update(path.read_bytes())
    return int.from_bytes(digest.digest()[:4], 'little')


def link(tree, app, tc, package=False):
    spec = importlib.util.spec_from_file_location('fm1_build', tree / 'tools/build.py')
    b = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(b)
    # Use the pinned functions directly, never main() (identity + packaging).
    b.ROOT, b.APP, b.OUT = tree, app, app / 'build'
    b.GEN, b.LDR = b.OUT / 'gen', b.OUT / 'loader'
    b.NAME = b.STEM = 'amass20'
    b.PRODUCT, b.OPEN = DEV_ID if package else TEST_ID, True
    if sys.platform == 'linux':
        label = source_label(app, tree)
        b.build_id = lambda: label
    b.CONF = dict(o2=['src/*.c', 'runtime/*.c'], include=['src', 'runtime'],
                  usb_host=True, usb_audio_in=True, usb_audio_out=True, midi_stamp=True,
                  lcd_panel=True, companion=False, ble=False,
                  usb_product='AMASS-20 FM-1',usb_manufacturer='krachmaninoff')
    if tc is None:
        b.CONF.update(o2=['src/*.c'],include=['src'])
        b.OPEN=False
        b.generate()
        b.build_host()
        host=b.OUT/'host'
        exe=host/'amass20_host'
        subprocess.run([exe,ROOT/'tests/fm1.txt',host],cwd=host,executable=exe,check=True)
        print('Simulator artifacts:',host)
        return
    if b.touch_app():
        raise SystemExit('APP_TOUCH must be absent')
    b.CFLAGS += ['-DLCD_BAUD=4u', '-fno-fast-math', '-ffp-contract=off']
    if package:
        b.fm1pkg_make.SDK=baseline.SDK
        for name,digest in b.SDK_SHA256.items():
            if hashlib.sha256(b.fm1pkg_make.sdk_file(name)).hexdigest()!=digest:
                raise SystemExit('Incorrect SDK payload: '+name)
        ota=b.build_loader()
    else:
        b.CFLAGS.append(f'-DOTA_REC_NAME="{TEST_ID}"')
        loader_link(b)
    b.generate()
    # ld.lld is called directly by fm1-base; clang normally supplies this archive.
    rt = tc.parent / 'lib/clang/23/lib/pi32v2/libclang_rt.builtins.a'
    shutil.copyfile(rt, tree / 'builtins.a')
    os.environ['FM1B_OPEN_LDFLAGS'] = 'builtins.a -Map=amass20/build/link.map'
    print('O2:', *(f.name for f in b.o2_files()), flush=True)
    try:
        img, syms, dis, ram = b.build_app()
    finally:
        # build_app extracts sections for static checks. Keep only the ELF,
        # diagnostics and object files, never a standalone flash image.
        for name in ('amass20.bin', 'ramtext.bin', 'data.bin', 'text.bin'):
            (b.OUT / name).unlink(missing_ok=True)
    b.write_sizes(img, syms)
    if not package:
        check_elf(b.OUT / 'amass20.elf')
    print('LINKED', b.OUT, (b.OUT / 'sizes.json').read_text())
    errors, notes = b.check(img, syms, dis, ram)
    errors += b.mmio_check()
    for note in notes:
        if '64-bit multiplies inlined beside loads' in note:
            errors.append(note)
        print('note:', note)
    if errors:
        raise SystemExit('Post-link checks failed:\n' + '\n'.join(errors))
    if package:
        maker=b.fm1pkg_make
        pkg=maker.ufw(maker.flash_image(img,maker.KEY,b.APP_END),ota,DEV_ID)
        audit=verify_fwsc.verify(pkg,DEV_ID,img,ota)
        if (audit['loader_id_strings']!=['ota-FM-1_900'] or
            audit['loader_sha256']!=hashlib.sha256((b.LDR/'loader.bin').read_bytes()).hexdigest() or
            b'ota-FM-1_015' not in img or TEST_ID.encode() in img):
            raise SystemExit('Loader image, staging record or application identity mismatch')
        audit.update(build_id=f'{b.build_id():08X}', base=baseline.BASE_REV,bsp=baseline.BSP_REV,
                     sdk=baseline.SDK_REV, sizes=json.loads((b.OUT/'sizes.json').read_text()),
                     status='Development only; physical hardware and recovery unverified')
        return pkg,audit


def source_revision():
    def git(*args):
        return subprocess.check_output(['git',*args],cwd=ROOT,text=True).strip()
    paths=['src','platform','tools','tests','fmhub.json','docs/card.png','release.json',
           'LICENSE','THIRD_PARTY.md','licensing-notices','.github/workflows']
    if git('status','--porcelain','--untracked-files=all','--',*paths):
        raise SystemExit('Package requires committed source, tools, metadata and tests')
    return git('rev-parse','HEAD')


def export_candidate(pkg,audit,commit):
    if source_revision()!=commit:
        raise SystemExit('Source changed during build')
    digest=audit['package_sha256']
    audit['commit']=commit
    dest=baseline.BUILD/'candidates'/commit[:12]
    dest.mkdir(parents=True,exist_ok=True)
    file=dest/'AMASS-20-dev.fwsc'
    if file.exists():
        if file.read_bytes()!=pkg:
            raise SystemExit('Reproduction mismatch: previous candidate preserved')
        print('Reproduction: byte-identical')
    else:
        with file.open('xb') as f:
            f.write(pkg)
    baseline.verify(file,digest)
    (dest/'manifest.json').write_text(json.dumps(audit,indent=2,sort_keys=True)+'\n',encoding='utf-8')
    (dest/'SHA256SUMS').write_text(f'{digest}  {file.name}\n',encoding='ascii')
    print('Local development candidate:',file)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fetch',action='store_true',help='allow downloads of pinned build tools')
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--host',action='store_true',help='run the pinned board simulator')
    mode.add_argument('--candidate',action='store_true',help='build and verify a local development .fwsc')
    mode.add_argument('--release',action='store_true',help='stage the approved candidate and notices for GitHub Actions')
    args=parser.parse_args()
    if args.release:
        args.candidate=True
    adapter = ROOT / 'platform/fm1'
    if not all((adapter / name).is_file() for name in ('app.c', 'app.h')):
        parser.error(f'need app.c and app.h in {adapter}')
    baseline.BUILD.mkdir(exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='firmware-', dir=baseline.BUILD))
    commit=source_revision() if args.candidate else None
    print('Staging:', adapter, '->', run, flush=True)
    tree = run / 'amass20-loader-stage'
    app = stage(tree, adapter,args.candidate)
    with tempfile.TemporaryDirectory(dir=run) as tmp:
        environment = baseline.linux_env if sys.platform == 'linux' else baseline.windows_env
        env = environment(Path(tmp), target=not args.host, allow=args.fetch)
        env.pop('AC79_SDK', None)
        for key in os.environ.keys() - env.keys():
            del os.environ[key]
        os.environ.update(env)
        output=link(tree, app, None if args.host else Path(env['FM1B_OPEN_TC']),args.candidate)
        if args.candidate:
            export_candidate(*output,commit)
        if args.release:
            import release
            release.stage(tree,output[0],commit,baseline.BUILD/'release')


if __name__ == '__main__':
    main()
