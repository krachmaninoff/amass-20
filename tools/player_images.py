"""Capture the Web Player's own frames after building build/AMASS-20.html.
Run with uv run --with playwright --with pillow python tools/player_images.py.
"""
from base64 import b64decode
from io import BytesIO
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
edge = Path('C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe')


def capture(data):
    return Image.open(BytesIO(b64decode(data.split(',')[1]))).convert('RGB')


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
    page.locator('#algorithm').press('ArrowUp')
    bass = page.evaluate('face.toDataURL()')
    page.click('#osc')
    assert page.evaluate('w.desk_synths()===1')
    synths = page.evaluate('face.toDataURL()')
    page.click('#home')
    assert page.evaluate('face.toDataURL()') == bass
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
    browser.close()
