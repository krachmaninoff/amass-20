"""Package the shared C instrument as a private, standalone offline page."""
from base64 import b64encode
import subprocess
from check import ROOT, OUT, CORE

EXPORTS = ('web_init web_view web_model web_audio web_bytes web_title web_backup web_restore web_patch web_midi '
           'web_save web_name web_load web_page web_page_name web_knob web_tag '
           'web_from web_pair web_pull web_confirm note panic manual turn point action desk_dirty desk_bytes').split()

def build():
    OUT.mkdir(exist_ok=True)
    wasm = OUT / 'amass20.wasm'
    args = ['uv', 'run', '--offline', '--no-project', '--with', 'ziglang==0.14.1',
            'python', '-m', 'ziglang', 'cc', '-target', 'wasm32-wasi', '-mexec-model=reactor',
            '-std=c11', '-O2', '-Isrc', '-Wl,--strip-all', *['-Wl,--export='+n for n in EXPORTS],
            '-Wl,--export=analog_settings', '-Wl,--export=analog_status',
            'host/web.c', *CORE, '-o', str(wasm)]
    subprocess.run(args,cwd=ROOT,check=True)
    template = (ROOT / 'host/companion.html').read_text(encoding='utf-8')
    if template.count('@@MODULE@@')!=1:
        raise ValueError('missing module placeholder')
    page = OUT / 'AMASS-20.html'
    page.write_text(template.replace('@@MODULE@@',b64encode(wasm.read_bytes()).decode('ascii')),encoding='utf-8')
    print(page, page.stat().st_size, 'bytes')

if __name__ == '__main__':
    build()
