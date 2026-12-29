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


def sheet(name, frames):
    assert len(frames) % 3 == 0 and len(set(frames)) == len(frames)
    image = Image.new('RGB', (736, 248*(len(frames)//3)-8), '#080f12')
    for i, data in enumerate(frames):
        frame = capture(data)
        assert frame.size == (240, 240)
        image.paste(frame, (248*(i%3), 248*(i//3)))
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
    # Preview F50 Lunar Dust without changing the playing F08 Glass Dice.
    frames[-1] = page.evaluate('''() => {
        w.desk_open(0); w.desk_browse(49-w.web_index()); screen();
        const shot=face.toDataURL(); w.desk_cancel(); return shot;
    }''')
    sheet('pages.png', frames)

    # Exercise the actual save and recall flow in a fresh, memory-only tab.
    page.click('#settings')
    page.select_option('#rack', '1')
    picker = page.locator('#rack-art').evaluate('el => el.toDataURL()')
    page.click('#apply-rack')
    page.click('#store')
    page.click('#sel')
    assert page.evaluate('w.web_index()===w.web_factories() && w.current_rack()===1')
    page.select_option('#preset', '7')
    page.click('#load')
    assert page.evaluate('w.current_rack()===0')
    page.click('#arp')
    page.evaluate('() => {w.desk_browse(w.web_factories()-w.web_index()); refresh()}')
    library = page.evaluate('face.toDataURL()')
    page.click('#sel')
    assert page.evaluate('w.current_rack()===1 && w.web_from(3)===25 && w.web_from(6)===25')
    sheet('rack-recall.png', [picker, library, page.evaluate('face.toDataURL()')])
    browser.close()
