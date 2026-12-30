"""Package the shared C instrument as a private, standalone offline page."""
import argparse
from base64 import b64encode
import json
import re
import subprocess
from check import ROOT, OUT, CORE

EXPORTS = ('web_init web_view web_intro intro_duration web_model web_audio web_bytes web_title web_backup web_restore web_patch web_midi '
           'web_save web_name web_load web_page web_page_name web_knob web_knob_position web_tag '
           'web_from web_pair web_pull web_confirm web_step web_focus web_index web_accept web_wiring web_pending web_mode web_discard desk_disarm '
           'desk_mode desk_open desk_browse desk_group desk_trace desk_isolate desk_edit desk_cancel web_routes '
           'desk_tab desk_synths desk_filter desk_engine desk_all library_order '
           'choose_rack current_rack rack_name web_rack_card web_rack_tip web_factories web_preset_rack '
           'move_focus note panic manual turn point action desk_dirty desk_bytes').split()


def panel_art():
    """Use the firmware's engraved capitals and italic wordmark on the case."""
    source = (ROOT / 'src/panel.c').read_text(encoding='utf-8')
    font = source.split('static const uint8_t face[][7] = {')[1].split('};')[0]
    glyphs = {key: list(map(int, values.split(',')))
              for key, values in re.findall(r"\['(.)'\]=\{([0-9,]+)\}", font)}
    logo = re.findall(r'"([ #]+)"', source.split('static const char *const logo[] = {')[1].split('};')[0])
    if len(logo) != 7 or len(glyphs) < 36:
        raise ValueError('Check the panel artwork format')
    return json.dumps({'glyphs':glyphs,'logo':logo})

def build():
    OUT.mkdir(exist_ok=True)
    wasm = OUT / 'amass20.wasm'
    args = ['uv', 'run', '--offline', '--no-project', '--with', 'ziglang==0.14.1',
            'python', '-m', 'ziglang', 'cc', '-target', 'wasm32-wasi', '-mexec-model=reactor',
            '-std=c11', '-O2', '-Isrc', '-Wl,--strip-all', *['-Wl,--export='+n for n in EXPORTS],
            '-Wl,--export=analog_settings', '-Wl,--export=analog_status',
            'host/web.c', *CORE, '-o', str(wasm)]
    subprocess.run(args,cwd=ROOT,check=True)
    template = (ROOT / 'host/player.html.in').read_text(encoding='utf-8')
    if template.count('@@MODULE@@')!=1:
        raise ValueError('missing module placeholder')
    page = OUT / 'AMASS-20.html'
    page.write_text(template.replace('@@MODULE@@',b64encode(wasm.read_bytes()).decode('ascii'))
                    .replace('@@ART@@',panel_art()).replace('@@PANEL@@',(ROOT/'host/fm1.js').read_text(encoding='utf-8'))
                    .replace('@@STYLE@@',(ROOT/'host/fm1.css').read_text(encoding='utf-8')),encoding='utf-8')
    print(page, page.stat().st_size, 'bytes')
    return page

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pages', action='store_true', help='stage a local GitHub Pages site in build/pages')
    args = parser.parse_args()
    page = build()
    if args.pages:
        site = OUT / 'pages'
        site.mkdir(exist_ok=True)
        (site / 'index.html').write_bytes(page.read_bytes())
        print(site / 'index.html')
