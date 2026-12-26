"""Build only the pinned upstream FM-1 template. See README.md."""
import argparse
import hashlib
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import sysconfig
import tarfile
import tempfile
import urllib.request
import zipfile


BUILD = Path(__file__).resolve().parents[1] / 'build'
BASE = BUILD / 'fm1-base'
SDK = (Path(os.environ['AC79_SDK']).resolve() if sys.platform == 'linux' and os.environ.get('AC79_SDK')
       else BUILD / 'baseline-sdk')
BASE_REV = 'f5a9d4f89765a285c2d32b9acdf99bae33dc76ec'
BSP_REV = '3b42718c7987da38df2fa1f74c78d764a286e0ab'
SDK_REV = 'd179b4484759423312073f5fbb232501aa491047'
TAG = 'AC79NN_SDK_V1.2.1_2023-12-13'
RESOURCES = {
    'uboot.boot': '4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4',
    'cfg_tool.bin': '276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b',
    'cfg/eq_cfg_hw.bin': '41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d',
}
PILLOW = ('https://files.pythonhosted.org/packages/50/e2/7ad17747517e4c813dca78257d6bb593466f8231baf1384bc98d92745edb/'
          'pillow-13.0.0-cp314-cp314-win_amd64.whl',
          'f7cbb7a64e7ec664775195e4f81923bc8a93d9451b963f844e59118f63147a7a')
FRIBIDI = ('https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-fribidi-1.0.18-1-any.pkg.tar.zst',
           '4837d3626349c617aaa2db3d116f9b7ea208b11644f507a6a83eab36bb3ac920')
ZIG = ('https://files.pythonhosted.org/packages/9d/53/b15661c6f4442c0e1ec1223c17f7a47e5cc108cb171bbdadbc675479582d/'
       'ziglang-0.14.1-py3-none-win_amd64.whl',
       'e4f7e089a44d5ce34181853a90cdb8456e63c6640f5d44b844a117055326c375')
LLVM = ('https://github.com/jvitkauskas/pi32v2-llvm/releases/download/pi32v2-23.1.8-4/'
        'pi32v2-llvm-23.1.8-4-windows-x64.zip',
        'c6369ece528bdb768f5bd70401b0ac028955f0260e4672794bebc80da9a6c5cb')
LINUX_LLVM = ('https://github.com/jvitkauskas/pi32v2-llvm/releases/download/pi32v2-23.1.8-4/'
              'pi32v2-llvm-23.1.8-4-linux-x64.tar.xz',
              '9139a1a850f2af8a25539ebe57a7aa9e8c43c4de681c036d83037bd9eac4d9f4')

# Windows, open LLVM, unmodified template --no-ble. Not release artifacts.
TARGET = {
    'template.bin': 'be995b67e2d62ef442dc2a1584873bf343a1fd84ec97011c5bcc06368805a2ed',
    'loader/loader.bin': '92809f36ecc01773527654b5783f0038391a82a1139834aca5d2b5d7a5875744',
    'loader/ota.bin': '174900009da21558749cbc22de7731a79e53f6f7325ea872a693a51c1b96ddad',
    'template-usb.fwsc': '97356e8ed994b09bc528fe0ca78783e3a19637759c20f8076024e73acb57fcbd',
}
HOST_OUTPUT = {
    'screen-playing.png': '01f41c83e576bda458c76f2e47d6b6f00c311bc441dac16a4ce6de8f7a2c609d',
    'screen-ready.png': '49d336741e65d9566d28b53058906c30a4314f095ea893525aa1723c7902ab5d',
    'screen-settings.png': '5dec8bc8a461090231a55cebad0ac62c44ef697dc72603ef762eb0b12b228d0b',
    'note.wav': '17b3cfa1012be91a79b51bf2a53925aff300600dc4e89ce1df6bbc2867cbc294',
}


def git(repo, *args):
    return subprocess.check_output(['git', '--no-optional-locks', '--no-replace-objects', *args], cwd=repo)


def pin(repo, ref, expected):
    actual = git(repo, 'rev-parse', '--verify', ref).decode().strip()
    if actual != expected:
        raise SystemExit(f'{repo} {ref}: {actual}, expected {expected}')
    print(repo.name, ref, actual)


def verify(path, expected=None):
    with path.open('rb') as f:
        digest = hashlib.file_digest(f, 'sha256').hexdigest()
    print(digest, path.stat().st_size, path.name, flush=True)
    if expected and digest != expected:
        raise SystemExit(f'SHA256 mismatch: {path}, expected {expected}')
    return digest


def sdk_check():
    pin(SDK, 'HEAD', SDK_REV)
    pin(SDK, f'refs/tags/{TAG}^{{}}', SDK_REV)
    for rel, digest in RESOURCES.items():
        verify(SDK / 'cpu/wl82/tools' / rel, digest)


def source_check():
    pin(BASE, 'HEAD', BASE_REV)
    pin(BASE, f'{BASE_REV}:bsp', BSP_REV)
    pin(BASE / 'bsp', 'HEAD', BSP_REV)


def export(dst):
    # No local modifications, untracked Python modules, prior outputs or CRLF conversion.
    source_check()
    dst.mkdir()
    for src, rev, out in [(BASE, BASE_REV, dst), (BASE / 'bsp', BSP_REV, dst / 'bsp')]:
        data = git(src, '-c', 'core.autocrlf=false', 'archive', '--format=tar', rev)
        with tarfile.open(fileobj=io.BytesIO(data)) as archive:
            archive.extractall(out, filter='data')


def fetch(package, allow):
    url, digest = package
    cache = BUILD / 'baseline-downloads'
    cache.mkdir(exist_ok=True)
    path = cache / url.rsplit('/', 1)[1]
    if not path.exists():
        if not allow:
            raise SystemExit(f'Missing {path.name}; pass --fetch for pinned downloads')
        print('Downloading', url, flush=True)
        with tempfile.TemporaryDirectory(dir=cache) as tmp:
            part = Path(tmp) / path.name
            with urllib.request.urlopen(url, timeout=90) as response, part.open('xb') as f:
                shutil.copyfileobj(response, f)
            verify(part, digest)
            part.replace(path)
    else:
        verify(path, digest)
    return path


def linux_env(run, target, allow=False):
    """Use the same open toolchain release as the Windows device build."""
    if sysconfig.get_platform() != 'linux-x86_64' or sys.version_info < (3, 12):
        raise SystemExit('Use Linux x86-64 with Python 3.12 or newer')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('FM1', 'X0X_', 'JIELI_', 'AC79_'))}
    if target:
        sdk_check()
        archive = fetch(LINUX_LLVM, allow)
        with tarfile.open(archive, 'r:xz') as tar:
            tar.extractall(run, filter='data')
        tc = run / archive.name.removesuffix('.tar.xz') / 'bin'
        env.update(FM1B_TOOLCHAIN='open', FM1B_OPEN_TC=str(tc))
    return env


def windows_env(run, target, allow=False):
    """Unpack verified build tools into a fresh private directory; return child env."""
    if (sysconfig.get_platform() != 'win-amd64' or sys.implementation.cache_tag != 'cpython-314'
            or sysconfig.get_config_var('Py_GIL_DISABLED')):
        raise SystemExit('Use Windows x64 CPython 3.14 or the Linux export instructions')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('FM1', 'X0X_', 'PYTHON', 'ZIG_'))}
    env.update(PYTHONUTF8='1', PYTHONNOUSERSITE='1', PYTHONDONTWRITEBYTECODE='1',
               TMP=str(run), TEMP=str(run), PYTHONPATH=str(run), PATH=str(run) + os.pathsep + env['PATH'])
    with zipfile.ZipFile(fetch(PILLOW, allow)) as z:
        z.extractall(run)
    with tarfile.open(fetch(FRIBIDI, allow)) as archive:
        (run / 'fribidi.dll').write_bytes(archive.extractfile('ucrt64/bin/libfribidi-0.dll').read())
    if target:
        sdk_check()
        with zipfile.ZipFile(fetch(LLVM, allow)) as z:
            z.extractall(run)
        tc = next(run.glob('*/bin/clang.exe')).parent
        # open_tc() tests literal names before Windows resolves executables.
        for tool in ('clang', 'ld.lld'):
            os.link(tc / (tool + '.exe'), tc / tool)
        env.update(FM1B_TOOLCHAIN='open', FM1B_OPEN_TC=str(tc), AC79_SDK=str(SDK))
    else:
        # Upstream accepts one CC filename. Restrict paths passed through cmd.exe.
        if any(c in str(run) for c in '%!&|^()<>'):
            raise SystemExit('Use a checkout without cmd.exe metacharacters')
        with zipfile.ZipFile(fetch(ZIG, allow)) as z:
            z.extractall(run)
        cc = run / 'cc.cmd'
        cc.write_text('@"%~dp0ziglang\\zig.exe" cc -g0 %*\n')
        env.update(CC=str(cc), ZIG_GLOBAL_CACHE_DIR=str(run / 'global'), ZIG_LOCAL_CACHE_DIR=str(run / 'local'))
    return env


def build(src, env, target):
    cmd = [sys.executable, 'tools/build.py', 'template']
    out = src / 'template/build'
    if target:
        subprocess.run([*cmd, '--no-ble', '--sdk', SDK], cwd=src, env=env, check=True)
        for name, digest in TARGET.items():
            verify(out / name, digest)
        return
    # basic.txt needs the simulated Bluetooth stack. No radio SDK or hardware involved.
    for stem, flags, tests in [('template-usb', ['--no-ble'], ['screens', 'companion']),
                               ('template', [], ['basic'])]:
        subprocess.run([*cmd, '--host', *flags], cwd=src, env=env, check=True)
        host = out / 'host'
        exe = host / (stem + '_host')
        verify(exe)
        for test in tests:
            script = src / 'template/tests' / (test + '.txt')
            result = subprocess.run([exe, script, host], executable=exe, cwd=host, env=env,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if result.returncode:
                raise SystemExit(f'{script.name} failed:\n{result.stdout}')
            print('PASS', script.name, result.stdout.splitlines()[-1])
    for name, digest in HOST_OUTPUT.items():
        verify(host / name, digest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['check', 'export', 'host', 'target'])
    parser.add_argument('--fetch', action='store_true', help='allow pinned Windows dependencies')
    args = parser.parse_args()
    if args.action == 'check':
        source_check()
        sdk_check()
        return
    run = Path(tempfile.mkdtemp(prefix='baseline-', dir=BUILD))
    src = run / 'fm1-base'
    export(src)
    print(src, flush=True)
    if args.action != 'export':
        target = args.action == 'target'
        with tempfile.TemporaryDirectory(dir=run) as tmp:
            env = windows_env(Path(tmp), target, args.fetch)
            build(src, env, target)


if __name__ == '__main__':
    main()
