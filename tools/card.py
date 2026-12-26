"""Check the local development card, or rebuild it from the Glass Dice host shot."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CARD = ROOT / 'docs/card.png'
# Decoded RGB, top to bottom. Review the actual simulator shot before changing.
GLASS = '8ad1d9288a0d4045b2589a1c4a933e6c355435c3116fd6900b85204a9ec12442'
CHEAT = 'docs/AMASS-20-cheat-sheet.pdf'
PLAYER = 'https://krachmaninoff.github.io/amass-20/'
REVIEW = {'.wav', '.aif', '.aiff', '.flac', '.mp3', '.ogg', '.syx', '.sf2', '.sfz',
          '.pcm', '.rom', '.bank', '.am20', '.am20bank', '.bin', '.fwsc'}


def check_resources():
    # Early warning only. C arrays and the contents of packages need human review.
    for folder, dirs, names in os.walk(ROOT):
        if Path(folder) == ROOT:
            dirs[:] = [d for d in dirs if d not in {'.git', 'build', 'presets', '.venv'}]
        for name in names:
            if Path(name).suffix.lower() in REVIEW:
                raise ValueError(f'review resource before using this draft: {Path(folder) / name}')


def metadata(path=ROOT / 'fmhub.json'):
    def unique(pairs):
        if len(dict(pairs)) != len(pairs):
            raise ValueError('duplicate JSON field')
        return dict(pairs)

    data = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique)
    # Ownership codes come from the Hub after the maker submits the form.
    if not isinstance(data, dict):
        raise ValueError('expected a JSON object')
    what = data.pop('what', None)
    if 'play' in data and data.pop('play') != PLAYER:
        raise ValueError('unexpected player URL')
    if 'verify' in data:
        code = data.pop('verify')
        if not isinstance(code, str) or not re.fullmatch(r'hub-[a-zA-Z0-9]+', code):
            raise ValueError('invalid Hub verification code')
    if data != {'author': 'krachmaninoff', 'kinds': ['synth'], 'devices': ['m-vave-fm-1'],
                'image': 'docs/card.png', 'color': '#FFB64A',
                'cheat': 'https://raw.githubusercontent.com/krachmaninoff/amass-20/main/'+CHEAT,
                'sounds': 'own: 48 original AMASS-20 synthesizer presets'}:
        raise ValueError('unexpected card fields; review fmhub.json')
    if not (isinstance(what, str) and 20 <= len(what) <= 300 and
            'AMASS-20' in what and 'FM-1' in what and
            re.fullmatch(r"[A-Za-z0-9 ,.'-]+", what) and not re.search(r'\.\w', what)):
        raise ValueError('expected plain development text without links (20-300 characters)')
    return len(what)


def pixels(png):
    with Image.open(io.BytesIO(png), formats=['PNG']) as im:
        if im.size != (240, 240) or im.mode not in ('RGB', 'P') or im.info or im.n_frames != 1:
            raise ValueError('expected a single 240x240 opaque PNG without metadata')
        im.verify()
    with Image.open(io.BytesIO(png)) as im:
        rgb = im.convert('RGB')
    actual=hashlib.sha256(rgb.tobytes()).hexdigest()
    if actual != GLASS:
        raise ValueError(f'pixels differ from the reviewed Glass Dice screenshot; actual RGB SHA-256 {actual}')
    return rgb


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check', action='store_true', help='validate only (default)')
    mode.add_argument('--draft-play', action='store_true', help='preview player metadata under build only')
    mode.add_argument('--source', type=Path, help='rebuild docs/card.png from simulator glass.png')
    args = parser.parse_args()
    length = metadata()
    check_resources()
    if args.source:
        rgb = pixels(args.source.read_bytes())
        out = io.BytesIO()
        palette=rgb.getcolors(256)
        if palette:
            rgb=rgb.quantize(colors=len(palette),dither=Image.Dither.NONE)
        rgb.save(out, 'PNG', optimize=True)
        png = out.getvalue()
    else:
        png = CARD.read_bytes()
    if len(png) > 300_000:
        raise ValueError('card exceeds 300 KB')
    pixels(png)
    if not args.source:
        pdf = (ROOT / CHEAT).read_bytes()
        if not pdf.startswith(b'%PDF-') or not pdf.rstrip().endswith(b'%%EOF'):
            raise ValueError('invalid cheat sheet PDF')
    if args.source:
        CARD.write_bytes(png)
    if args.draft_play:
        draft = ROOT / 'build/fmhub.draft.json'
        draft.parent.mkdir(exist_ok=True)
        data = json.loads((ROOT / 'fmhub.json').read_text(encoding='utf-8'))
        data['play'] = PLAYER
        draft.write_text(json.dumps(data, indent=2)+'\n', encoding='utf-8')
        metadata(draft)
        print('Local draft only:', draft)
    print(f'Development card: {length} characters, 240x240 PNG, {len(png)} bytes, '
          f'SHA-256 {hashlib.sha256(png).hexdigest()}')
    print('Local checks passed. The Hub verifies ownership separately.')


if __name__ == '__main__':
    main()
