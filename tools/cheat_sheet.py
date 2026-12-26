"""Build the single-page FM-1 reference: uv run --no-project --with pymupdf python tools/cheat_sheet.py"""
from pathlib import Path
import pymupdf as pdf

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / 'docs/AMASS-20-cheat-sheet.pdf'
INK = (0.08, 0.13, 0.15)
TEAL = (0.00, 0.37, 0.34)
AMBER = (1, 0.71, 0.29)
PALE = (0.92, 0.96, 0.95)
WHITE = (1, 1, 1)


def build():
    doc = pdf.open()
    page = doc.new_page(width=595, height=842)
    doc.set_metadata({'title': 'AMASS-20 | FM-1 quick reference', 'author': 'krachmaninoff'})

    def box(x, y, w, h, color):
        page.draw_rect((x, y, x + w, y + h), color=None, fill=color)

    def text(x, y, label, size=10, font='helv', color=INK, end=566):
        if x + pdf.get_text_length(label, fontname=font, fontsize=size) > end:
            raise ValueError(f'Column overflow: {label}')
        page.insert_text((x, y), label, fontname=font, fontsize=size, color=color)

    def heading(x, y, n, label):
        box(x, y - 11, 19, 14, TEAL)
        text(x + 4, y, n, 9, 'cobo', WHITE)
        text(x + 26, y, label, 12, 'hebo')

    def section(x, y, n, label, rows):
        heading(x, y, n, label)
        for key, action in rows:
            y += 16
            text(x, y, key, 9, 'cobo', TEAL, x + 81)
            text(x + 82, y, action, 9.5, end=x + 260)

    box(28, 24, 539, 54, INK)
    text(40, 60, 'AMASS-20', 28, 'hebo', WHITE)
    text(220, 47, 'M-VAVE FM-1   /   QUICK REFERENCE', 11, 'cobo', AMBER)
    text(220, 64, 'Semi-modular mono synth     /     48 factory + 16 user sounds', 10, 'helv', WHITE)
    box(28, 78, 539, 24, AMBER)
    text(40, 94, 'PLAY', 11, 'cobo')
    text(77, 94, 'Panic: mute all sound. Play a new note to resume.', 10, 'hebo')
    text(351, 94, 'HOME', 11, 'cobo')
    text(390, 94, 'Cancel or return to filters.', 10, 'hebo')

    section(29, 129, '01', 'Browse and load', [
        ('PRESET', 'Browse sounds without loading.'), ('ALGO', 'Jump between sound groups.'),
        ('SEQ', 'Toggle the wiring preview.'), ('SELECT', 'Turn to inspect a cable.'),
        ('LFO', 'Isolate it or show all cables.'), ('SEL', 'Load and keep that input selected.')])
    section(307, 129, '02', 'Patch field', [
        ('SEQ', 'Enter from filters. Inside: request clear.'), ('SELECT / K1', 'Move across columns / rows.'),
        ('SEL', 'Pick either end, then the other end.'), ('K2 / LFO', 'Next connected input / isolate.'),
        ('EDIT / FX', 'Pull selected input / undo wiring.'), ('K4 / REC', 'Wheel / hold momentary switch.')])

    box(28, 242, 539, 152, PALE)
    page.insert_image((40, 252, 172, 384), filename=str(ROOT / 'docs/card.png'))
    text(188, 264, 'F08   /   GLASS DICE', 13, 'cobo', TEAL)
    text(188, 284, 'Hear what one cable changes', 15, 'hebo')
    for i, line in enumerate((
        '1.  Load Glass Dice with PRESET and SEL. Hold a note.',
        '2.  Turn K2 to FREQ. Press EDIT to pull the cable.',
        '3.  The pitch settles. The low-pass filter keeps stepping.',
        '4.  Press FX to reconnect the cable.')):
        text(188, 303 + i * 15, line, 10.5)
    text(188, 369, 'WHITE to SAMP   /   PULS to CLOCK   /   HOLD to FREQ and LPF', 9, 'cobo', TEAL)
    text(188, 383, 'One output can feed several inputs. Each input takes one cable.', 9.5)

    heading(29, 419, '03', 'Edit the sound')
    text(225, 419, 'Turn ALGO for edit pages. Hold FX while turning for fine steps.', 10)
    columns = (36, 174, 273, 371, 467, 566)
    rows = [('PAGE / SHORTCUT', 'K1', 'K2', 'K3', 'K4'),
            ('Filters / HOME', 'HP cutoff', 'HP peak', 'LP cutoff', 'LP peak'),
            ('Oscillator 1 / EDIT', 'Wave', 'Scale', 'Pulse width', 'Level'),
            ('Oscillator 2 / EDIT', 'Wave', 'Scale', 'Pitch interval', 'Level'),
            ('Pitch', 'Master tune', 'Glide', 'MG / Total', 'EG1 / Ext'),
            ('Filter modulation', 'HP MG', 'HP EG2', 'LP MG', 'LP EG2'),
            ('Envelope 1 / ENV', 'Delay', 'Attack', 'Release', 'EG2 hold'),
            ('Envelope 2 / ENV', 'Attack', 'Decay', 'Sustain', 'Release'),
            ('MG + ESP / LFO', 'MG rate', 'Shape', 'Input gain', 'Threshold'),
            ('ESP + filter / LFO', 'Low cut', 'High cut', 'CV adjust', 'Early / Late')]
    for i, row in enumerate(rows):
        top = 431 + 17 * i
        if not i or i % 2 == 0:
            box(28, top, 539, 17, PALE if i else INK)
        for j, value in enumerate(row):
            text(columns[j], top + 12, value, 9.5, 'hebo' if not i or not j else 'helv',
                 WHITE if i == 0 else INK, columns[j+1] - 4)
    text(29, 616, 'From filters, tap EDIT, ENV or LFO again to alternate its two pages. SEL opens the patch field.', 10)
    section(29, 644, '04', 'Save a sound', [
        ('SAVE', 'Wait for silence, then open Save.'), ('PRESET', 'Choose U01 to U16.'),
        ('K1 / K2', 'Move cursor / change letter.'), ('SEL', 'Save. Confirm again to overwrite.')])
    section(307, 644, '05', 'MIDI and clock', [
        ('GLO twice', 'K1 channel, K2 source, K3 tempo.'), ('K4', 'MG sync: free, 1/16 through 1 bar.'),
        ('SEL / REC', 'Internal start or stop / continue.'), ('SELECT / EDIT', 'Choose target / arm MIDI learn.')])
    box(28, 723, 539, 66, PALE)
    text(39, 740, 'GLO + FX', 10, 'cobo', TEAL)
    text(111, 740, 'Press GLO, then FX. SEL toggles analog mode. K1 shape, K2 drive, K3 drift, K4 knob travel.', 10)
    text(39, 758, 'USB', 10, 'cobo', TEAL)
    text(111, 758, 'GLO then SEL switches USB role. Use external power for controllers in host mode.', 10)
    text(39, 776, 'ESP', 10, 'cobo', TEAL)
    text(111, 776, 'In USB device mode, GLO then EDIT enables computer audio for the signal processor.', 10)
    text(29, 808, 'AMASS-20   /   v1.1', 9, 'cobo', TEAL)
    text(345, 808, 'github.com/krachmaninoff/amass-20', 10, 'hebo', TEAL)
    page.insert_link({'kind':pdf.LINK_URI, 'from':pdf.Rect(342,794,562,813),
                      'uri':'https://github.com/krachmaninoff/amass-20'})
    doc.save(DEST, garbage=4, deflate=True, no_new_id=True)
    doc.close()
    with pdf.open(DEST) as result:
        assert len(result)==1 and 'GLASS DICE' in result[0].get_text()
        (ROOT / 'build').mkdir(exist_ok=True)
        result[0].get_pixmap(matrix=pdf.Matrix(1.5,1.5)).save(ROOT / 'build/cheat-sheet-preview.png')
    print(DEST, DEST.stat().st_size, 'bytes')


if __name__ == '__main__':
    build()
