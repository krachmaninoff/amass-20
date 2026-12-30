"""Capture the Web Player's own frames after building build/AMASS-20.html.
Run with uv run --with playwright --with pillow python tools/player_images.py.
"""
from base64 import b64decode
from io import BytesIO
from pathlib import Path
import subprocess
import sys
from PIL import Image
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
edge = Path('C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe')


def capture(data):
    return Image.open(BytesIO(b64decode(data.split(',')[1]))).convert('RGB')


def contrast(image, box):
    def luminance(rgb):
        channels = [v/255 for v in rgb]
        r,g,b = [v/12.92 if v<=.04045 else ((v+.055)/1.055)**2.4 for v in channels]
        return .05+.2126*r+.7152*g+.0722*b
    colors = image.crop(box).getcolors()
    assert colors and len(colors)==2, (box,colors)
    lo,hi = sorted(luminance(rgb) for _,rgb in colors)
    return hi/lo


def sheet(name, frames, columns=3):
    assert len(frames) % columns == 0 and len(set(frames)) == len(frames)
    image = Image.new('RGB', (248*columns-8, 248*(len(frames)//columns)-8), '#080f12')
    for i, data in enumerate(frames):
        frame = capture(data)
        assert frame.size == (240, 240)
        image.paste(frame, (248*(i%columns), 248*(i//columns)))
    image.save(root / 'docs' / name)


with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=str(edge) if edge.exists() else None)
    page = browser.new_page()
    page.goto((root / 'build/AMASS-20.html').as_uri())
    page.wait_for_selector('#pages button:nth-child(6)')
    boot = capture(page.evaluate('() => {screen(w.web_intro(920));return face.toDataURL()}'))
    logo = boot.crop((28, 14, 212, 35))
    logo.save(root / 'docs/boot-logo.png', transparency=logo.getpixel((0, 0)))
    frames = page.locator('#pages canvas').evaluate_all('list => list.map(c=>c.toDataURL())')
    assert len(frames) == 6
    # Capture the same preset across the list, category and synth-only tabs.
    frames[-1] = page.evaluate('''() => {
        w.desk_open(0); screen();
        const shot=face.toDataURL(); w.desk_cancel(); return shot;
    }''')
    sheet('pages.png', frames)
    page.click('#arp')
    page.locator('#presets').press('ArrowUp')
    page.locator('#presets').press('ArrowUp')
    assert page.evaluate('w.web_index()===51 && w.current_rack()===0')
    mixed = page.evaluate('face.toDataURL()')
    assert page.evaluate('w.web_routes()===1')
    page.locator('#select').press('ArrowUp')
    assert page.evaluate('face.toDataURL()') == mixed
    page.click('#patch')
    wiring = page.evaluate('face.toDataURL()')
    page.click('#patch')
    assert page.evaluate('face.toDataURL()') == mixed
    page.locator('#algorithm').press('ArrowUp')
    bass = page.evaluate('face.toDataURL()')
    page.click('#osc')
    assert page.evaluate('w.desk_synths()===1')
    synths = page.evaluate('face.toDataURL()')
    page.click('#home')
    assert page.evaluate('face.toDataURL()') == bass
    page.click('#home')
    page.click('#arp')
    assert page.evaluate('face.toDataURL()') == bass
    page.locator('#k0').press('ArrowUp')
    assert page.evaluate('w.web_index()===51')
    sorted_bass = page.evaluate('face.toDataURL()')
    page.click('#arp')
    assert page.evaluate('w.web_index()===51')
    numbered = page.evaluate('face.toDataURL()')
    sheet('sorting.png', [sorted_bass, numbered, wiring])
    page.locator('#k0').press('ArrowDown')
    assert page.evaluate('face.toDataURL()') == mixed
    for _ in range(2):
        page.locator('#presets').press('ArrowDown')
    assert page.evaluate('w.web_index()===7')
    assert page.evaluate('w.web_routes()===4')
    routes = [page.evaluate('face.toDataURL()')]
    page.locator('#select').press('ArrowUp')
    routes.append(page.evaluate('face.toDataURL()'))
    page.click('#patch')
    routes.append(page.evaluate('face.toDataURL()'))
    sheet('routes.png', routes)
    # Full key outline and rightmost digit share the same margin.
    for data, top in zip(routes, (173, 173, 206)):
        row = capture(data).crop((0, top, 240, top+13))
        xs = [x for x in range(240) if any(max(row.getpixel((x,y)))>100 for y in range(13))]
        assert xs[0] == 239-xs[-1] and xs[0] >= 16
    page.click('#patch')
    page.locator('#select').press('ArrowDown')
    assert page.evaluate('face.toDataURL()') == routes[0]
    page.click('#home')
    sheet('inventory.png', [mixed, bass, synths])

    # Exercise the actual save and recall flow in a fresh, memory-only tab.
    page.click('#arp')
    page.click('#osc')
    page.locator('#presets').press('ArrowUp')
    picker = page.evaluate('face.toDataURL()')
    page.click('#sel')
    assert page.evaluate('w.current_rack()===1 && w.web_index()===7')
    page.click('#store')
    page.click('#sel')
    assert page.evaluate('w.web_index()===w.web_factories() && w.current_rack()===1')
    page.select_option('#preset', '7')
    page.click('#load')
    assert page.evaluate('w.current_rack()===0')
    page.click('#arp')
    for engine in range(2):
        page.locator('#k1').press('ArrowUp')
    assert page.evaluate('w.web_index()===48 && w.current_rack()===0')
    prism = page.evaluate('face.toDataURL()')
    page.locator('#presets').press('ArrowUp')
    assert page.evaluate('w.web_index()===63 && w.current_rack()===0')
    saved = page.evaluate('face.toDataURL()')
    page.click('#arp')
    sheet('engine-filter.png', [prism,saved,page.evaluate('face.toDataURL()')])
    page.evaluate('() => {w.desk_group(-1); refresh()}')
    library = page.evaluate('face.toDataURL()')
    page.click('#sel')
    assert page.evaluate('w.current_rack()===1 && w.web_from(3)===25 && w.web_from(6)===25')
    sheet('rack-recall.png', [picker, library, page.evaluate('face.toDataURL()')])
    # Each thumbnail shows its own factory wiring and selected jack.
    bays = page.evaluate('''() => [7,...Array.from({length:15},(_,i)=>48+i)].map((slot,id)=>{
        if(!w.web_load(slot) || w.current_rack()!==id || w.web_index()!==slot)
            throw Error('Wrong rack for program '+slot);
        w.web_page(0); screen(); return face.toDataURL();
    })''')
    sheet('patchbays.png', bays, columns=4)
    # Drive a separate offline voice in audio sample time for repeatable motion.
    demo = browser.new_page()
    demo.add_init_script('window.AudioContext=window.webkitAudioContext=undefined')
    demo.goto((root / 'build/AMASS-20.html').as_uri())
    demo.wait_for_selector('#pages button:nth-child(6)')
    demo.wait_for_timeout(2500)
    demo.evaluate('w.web_init(44100)')
    slots = demo.evaluate('''() => {
        w.desk_open(0);
        w.desk_filter(1);
        const shots=Array.from({length:w.web_factories()},(_,i)=>{
            if(w.web_index()!==i)throw Error('Numeric order at '+i);
            screen();const frame=face.toDataURL();w.desk_browse(1);return frame;
        });
        w.desk_cancel();return shots;
    }''')
    # Selected name, selected category pictogram, previous row engine and icon.
    boxes = [(46,81,224,95),(52,99,61,108),(178,100,224,107),(178,65,224,72),(154,64,163,73)]
    ratios = [contrast(frame,box) for frame in map(capture,slots) for box in boxes]
    print(f'{len(slots)} numbered presets: minimum contrast {min(ratios):.2f}:1')
    assert min(ratios)>=4.5
    algo = demo.evaluate('''() => [48,49,51,58,52,53,62,7].map((slot,i)=>{
        w.panic(); if(!w.web_load(slot)) throw Error('Preset '+slot);
        w.web_page(i+2); w.note(0,53); w.web_audio(1764); screen(); return face.toDataURL();
    })''')
    sheet('algo.png', algo, columns=4)
    comparison = demo.evaluate('''() => [1,2,9].flatMap(view=>[48,49,62,52].map(slot=>{
        w.panic(); if(!w.web_load(slot)) throw Error('Preset '+slot);
        if(view===9 && w.web_pair(23,15)!==1) throw Error('WHITE to INPUT');
        w.web_page(view); w.note(0,53); w.web_audio(1764); screen(); return face.toDataURL();
    }))''')
    sheet('instruments.png', comparison, columns=4)
    # Release notes: Sounds, read-only route preview and a live PRISM editor.
    sheet('v1.3.png', [routes[1], routes[2], comparison[4]])
    all_views = demo.evaluate('''() => [1,2,3,4,5,6,7,8,9].map(view=>[7,...Array.from({length:15},(_,i)=>48+i)].map(slot=>{
        w.panic(); if(!w.web_load(slot)) throw Error('Preset '+slot);
        w.web_page(view); w.note(0,53); w.web_audio(1764); screen(); return face.toDataURL();
    }))''')
    for view, frames in enumerate(all_views, 1):
        sheet(root / f'build/rack-view-{view}.png', frames, columns=4)
    scenes = [(48, 2), (49, 3), (62, 2), (51, 2), (52, 2), (61, 2),
              (49, 9), (52, 7), (62, 8)]
    stills = []
    movie = '--video' in sys.argv
    if movie:
        encoder = subprocess.Popen([
            'ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24',
            '-s', '240x240', '-r', '25', '-i', '-', '-vf', 'scale=720:720:flags=neighbor',
            '-c:v', 'libx264', '-crf', '12', '-pix_fmt', 'yuv420p', '-movflags', '+faststart',
            str(root / 'build/AMASS-20-tour.mp4')], stdin=subprocess.PIPE)
        for data in (mixed, *routes, bass, sorted_bass, numbered, wiring, synths, bays[4], *comparison[:4]):
            encoder.stdin.write(capture(data).tobytes()*50)
    for slot, view in scenes:
        assert demo.evaluate('([slot,view])=>{w.panic();if(!w.web_load(slot))return false;'
                             'if(view===9 && w.web_pair(23,15)!==1)return false;'
                             'w.web_page(view);w.note(0,53);return true}', [slot, view])
        frames = demo.evaluate('''() => Array.from({length:50},(_,i)=>{
            if(i===18) w.note(0,-1);
            if(i===30) w.note(0,60);
            if(i===43) w.note(0,-1);
            w.web_audio(1764); screen(); return face.toDataURL();
        })''')
        if view != 1:
            assert len(set(frames)) > 2, (slot, view)
        if slot == 62 and view == 2:
            sheet(root / 'build/ribbon-motion.png', [frames[i] for i in (0, 3, 6, 12, 24, 31)])
        stills.append(frames[3])
        if movie:
            for data in frames:
                encoder.stdin.write(capture(data).tobytes())
    if movie:
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError('Tour encoding failed')
    sheet('editors.png', stills)
    browser.close()
