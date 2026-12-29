"""Build and execute portable C11 experiments in an isolated output directory."""
import os
from pathlib import Path
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build'


def build(name, sources, shared=False):
    OUT.mkdir(exist_ok=True)
    suffix = ('.dll' if os.name == 'nt' else '.so') if shared else ('.exe' if os.name == 'nt' else '')
    out = OUT / (name + suffix)
    cc = shlex.split(os.environ.get('CC', 'cc'))
    if not os.environ.get('CC') and os.name == 'nt':
        cc = ['uv', 'run', '--no-project', '--with', 'ziglang==0.14.1', 'python', '-m', 'ziglang', 'cc']
    flags = ['-std=c11', '-O2', '-UNDEBUG', '-Wall', '-Wextra', '-Werror', '-Isrc']
    if shared:
        flags += ['-shared', '-fPIC']
    subprocess.run([*cc, *flags, *sources, '-o', out, '-lm'], cwd=ROOT, check=True)
    return out


CORE = [f'src/{module}.c' for module in ('midi','filter','esp','panel','patch','voice','controls',
                                       'factory','bank','engine','library','rack')]

if __name__ == '__main__':
    for name in sys.argv[1:] or ['midi', 'filter', 'esp', 'panel', 'voice','factory','bank','engine','library','reference','ring','calibration','analog','racks']:
        sources = [f'src/{name}.c'] if name in ('midi','filter','esp') else CORE
        if name=='fm1':
            sources = ['-DPLAT_HOST', '-Ibuild/fm1-base/include', *CORE]
        binary = build(name, [f'tests/{name}.c', *sources])
        subprocess.run([binary], cwd=ROOT, check=True)
