"""Run the browser rack picker and capture both 240px panel views.

uv run --with playwright --with pillow python -B tools/rack_preview.py
"""
from base64 import b64decode
from io import BytesIO
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright

build = Path(__file__).resolve().parents[1] / 'build'
edge = Path('C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe')


def capture(page, name):
    data = page.locator(name).evaluate('el => el.toDataURL()')
    return Image.open(BytesIO(b64decode(data.split(',')[1]))).convert('RGB')


with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=str(edge) if edge.exists() else None)
    page = browser.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto((build / 'AMASS-20.html').as_uri())
    page.wait_for_selector('#pages button:nth-child(6)')
    page.click('#settings')
    assert page.locator('#rack option').count() == 16
    cards = Image.new('RGB', (984, 984), '#10181b')
    panels = cards.copy()
    for i in range(16):
        xy = (248 * (i % 4), 248 * (i // 4))
        page.select_option('#rack', str(i))
        assert page.evaluate('w.current_rack()') == max(0, i-1)
        cards.paste(capture(page, '#rack-art'), xy)
        page.click('#apply-rack')
        assert page.evaluate('w.current_rack()') == i
        assert page.evaluate('w.web_index()===7 && !w.desk_dirty()')
        panels.paste(capture(page, '#face'), xy)
    page.select_option('#rack', '0')
    page.click('#apply-rack')
    assert capture(page, '#face').tobytes() == panels.crop((0, 0, 240, 240)).tobytes()
    assert not errors, errors
    cards.save(build / 'rack-cards.png')
    panels.save(build / 'rack-panels.png')
    browser.close()
