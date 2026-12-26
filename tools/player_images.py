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


with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=str(edge) if edge.exists() else None)
    page = browser.new_page()
    page.goto((root / 'build/AMASS-20.html').as_uri())
    page.wait_for_selector('#pages button:nth-child(6)')
    boot = capture(page.evaluate('() => {screen(w.web_intro(920));return face.toDataURL()}'))
    logo = boot.crop((28, 14, 212, 35))
    logo.save(root / 'docs/boot-logo.png', transparency=logo.getpixel((0, 0)))
    frames = page.locator('#pages canvas').evaluate_all('list => list.map(c=>c.toDataURL())')
    assert len(set(frames)) == 6
    sheet = Image.new('RGB', (736, 488), '#080f12')
    for i, data in enumerate(frames):
        sheet.paste(capture(data), (248*(i%3), 248*(i//3)))
    sheet.save(root / 'docs/pages.png')
    browser.close()
