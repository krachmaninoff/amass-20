"""Render the FM-1 control map and patchbay synth guide with PyMuPDF."""
from pathlib import Path
import re
import pymupdf as pdf

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / 'docs/AMASS-20-cheat-sheet.pdf'
INK = (.07, .13, .15)
TEAL = (0, .34, .31)
AMBER = (1, .71, .29)
PALE = (.94, .94, .94)
WHITE = (1, 1, 1)

# In picker order. The patch tips start from the listed factory programs.
GUIDE = {
    'MS-20': ('Korg MS-20 · Subtractive synthesis',
              'Two resonant filters turn a thick bass into a sharp whistle.',
              'Pull FREQ. The filter keeps stepping as the pitch settles.'),
    'PRISM': ('Buchla-style wavefolder',
              'Folding the wave back on itself adds a bright, brassy rasp.',
              'Replace TRI with WHEEL at FOLDS. Sweep K4.'),
    'ORBIT': ('DX-style FM · Phase modulation',
              'One oscillator shifts the phase of another. Listen for a',
              'glassy chime that turns metallic. Pull INDEX to steady it.'),
    'RATCHET': ('Prophet-style hard-sync lead',
                'Each cycle restarts a second oscillator. Its growl sweeps',
                'up while the note stays put. Try WHEEL into RATIO.'),
    'ANCHOR': ('SH-101-style sub-octave bass',
               'A divider adds a deep tone one octave below the key.',
               'Pull DEPTH to hear the pulsing bass become continuous.'),
    'CHANCEL': ('Hammond-style drawbar organ',
                'Upper harmonics swell above a round, flute-like tone.',
                'Patch WHEEL to STOPS and raise K4 for a brighter reed.'),
    'ALLOY': ('Additive bell synth · Inharmonic tones',
              'An off-harmonic upper tone gives each strike a bright',
              'metallic ping. Pull STRIK to hear it fade as the note rises.'),
    'TRESTLE': ('Karplus-Strong-style string model',
                'Noise excites a short loop. A grainy attack gives way to',
                'a pitched twang. Try PINK into EXCIT for a softer scrape.'),
    'CANE': ('Waveguide woodwind · Reed and bore',
             'A nonlinear reed feeds a tuned tube. The tone alternates',
             'between breath and buzz. Try TRI into AIR for softer pulses.'),
    'THROAT': ('FOF-style vocal formant synth',
               'A shifting band of harmonics suggests changing vowels.',
               'Hold one note and sweep WHEEL into MOUTH with K4.'),
    'GONG': ('West Coast complex oscillator',
             'Two oscillators bend each other, producing a dark clang',
             'with beating overtones. Patch WHEEL to MASS and turn K4.'),
    'RELAY': ('CMOS logic synth · Exclusive OR',
              'Two pulse states combine into a hollow, buzzy lead.',
              'Patch TRI to B to flip the pulse pattern at the MG rate.'),
    'LOOM': ('Modular sample-and-hold synth',
             'A pitch-linked clock freezes tiny slices of the waveform.',
             'Sweep WHEEL into RATE for a grainy, ringing edge.'),
    'TERRACE': ('Low-bit digital synth · Quantization',
                'A staircase of voltage levels gives the note a gritty edge.',
                'Pull BITS to hear a fixed resolution instead of two.'),
    'EMBER': ('Buchla-style low-pass gate',
              'Brightness and volume decay together like a wooden pluck.',
              'Replace PULS with TRI at OPEN for a softer swell.'),
    'MURMUR': ('String ensemble · Detuned triangles',
               'Closely spaced pitches drift in and out of phase, giving',
               'a soft chorus. Patch WHEEL to SPACE to vary the beating.'),
}


def rack_data():
    source = (ROOT/'src/rack.c').read_text(encoding='utf-8')
    panels = re.findall(r'\[RACK_\w+\]\s*=\s*\{"([A-Z0-9-]+)"[^}]+?0x([\da-fA-F]{6}),', source)
    factory = (ROOT/'src/factory.c').read_text(encoding='utf-8')
    programs = re.findall(r'\{"[A-Z]+","([A-Z0-9 -]+)"', factory)
    if [p[0] for p in panels] != list(GUIDE) or len(programs)!=63 or programs[7]!='GLASS DICE':
        raise ValueError('Review guide against rack and factory order')
    for i, (name, color) in enumerate(panels):
        slot = 8 if not i else 48+i
        yield name, tuple(c/255 for c in bytes.fromhex(color)), f'F{slot:02}  {programs[slot-1]}'


def build():
    doc = pdf.open()
    page = doc.new_page(width=595, height=842)
    doc.set_metadata({'title': 'AMASS-20 | FM-1 controls and patchbay synths', 'author': 'krachmaninoff'})

    def bar(x, y, width, height, color):
        page.draw_rect((x, y, x+width, y+height), color=None, fill=color)

    def text(x, y, label, size=8.7, font='helv', color=INK, end=571):
        if x + pdf.get_text_length(label, fontname=font, fontsize=size) > end:
            raise ValueError(f'Column overflow: {label}')
        page.insert_text((x, y), label, fontname=font, fontsize=size, color=color)

    def heading(x, y, title, width=266):
        bar(x, y, width, 16, INK)
        text(x+6, y+11.5, title[:2], 10, 'cobo', AMBER)
        text(x+26, y+11.5, title[2:].strip(), 10, 'hebo', WHITE, x+width)

    def section(x, y, title, rows):
        heading(x, y, title)
        y += 18
        for key, action in rows:
            text(x+5, y+9, key, 8.6, 'cobo', TEAL, x+69)
            text(x+70, y+9, action, end=x+265)
            y += 10.2
        return y+4.5

    bar(24, 19, 547, 43, INK)
    page.insert_image((36, 29, 220, 50), filename=str(ROOT/'docs/boot-logo.png'))
    text(36, 57, 'M-VAVE FM-1    CONTROL MAP', 8, 'cobo', WHITE)
    text(245, 34, 'SEQ   Open patch field', 10, 'hebo', WHITE)
    for x, key, action in [(245, 'SELECT', 'Column'), (362, 'K1', 'Row'), (447, 'SEL', 'Pick jack')]:
        text(x, 51, key, 11, 'cobo', AMBER)
        text(x+7*len(key)+5, 51, action, 10, 'hebo', WHITE)
    bar(24, 62, 547, 15, PALE)
    text(29, 72.5, 'ARP opens Sounds. EDIT opens Synths. Turn PRESET and press SEL to switch synth while keeping your patch.', 8.5, 'hebo', TEAL)
    a = section(24, 81, '01   Performance', [
        ('Keys', 'Play F3 to G5. Any control skips the intro.'),
        ('MASTER', 'Set the output level.'),
        ('OCT -', 'Lower the next notes by one octave (min -4).'),
        ('OCT +', 'Raise the next notes by one octave (max +4).'),
        ('PLAY', 'Panic: silence notes and stop transport.'),
        ('REC', 'Hold to close the manual switch.'),
    ])
    a = section(24, a, '02   Sound navigation', [
        ('HOME', 'Return to the filter page.'),
        ('ALGO', 'Cycle through the eight module pages below.'),
        ('EDIT', 'Alternate oscillator 1 and oscillator 2.'),
        ('ENV', 'Alternate envelope 1 and envelope 2.'),
        ('LFO', 'Alternate the two modulation and ESP pages.'),
        ('FX held', 'Turn a parameter knob in fine steps.'),
        ('SEL', 'Enter the patch field from a sound page.'),
    ])
    b = section(305, 81, '03   Browse sounds    ·    ARP opens the library', [
        ('PRESET', 'Scroll sounds. ARP shows all categories.'),
        ('ALGO', 'Filter by type. Each type remembers its place.'),
        ('SEQ', 'MAP previews wiring. LIST returns to Sounds.'),
        ('SELECT', 'Step through routes when two or more exist.'),
        ('LFO', 'Isolate the selected route.'),
        ('SEL', 'Load sound and rack. Confirm to discard edits.'),
        ('K1', 'Sort: number (default), mixed, synth or A-Z.'),
        ('HOME', 'Back out one level.'),
    ])
    b = section(305, b, '04   Store a sound    ·    SAVE opens user slots', [
        ('Before save', 'Release the keys and let the sound fade.'),
        ('PRESET', 'Choose a destination from U01 to U16.'),
        ('K1', 'Move the name cursor.'),
        ('K2', 'Change the selected character.'),
        ('SEL', 'Save current rack and patch. Confirm to replace.'),
        ('HOME', 'Cancel without saving.'),
    ])
    text(29, a+4, 'Amber: jack. Teal: source. Filled key, outlined action.', 8.5, 'hebo', TEAL, 290)
    y = max(a, b)+2

    def table(columns, rows, height=11.6):
        nonlocal y
        for i, row in enumerate(rows):
            if not i:
                heading(24, y, row[0], 547)
            elif not i % 2:
                bar(24, y, 547, height, (.965, .975, .975))
            for j, value in enumerate(row):
                if not i and not j:
                    continue
                text(columns[j], y+(11.5 if not i else height-3.5), value, 8.5, 'hebo' if not i or not j else 'helv',
                     AMBER if not i else INK, columns[j+1]-3)
            y += height if i else 16

    table((29, 155, 260, 365, 470, 573), [
        ('05   Sound pages', 'K1', 'K2', 'K3', 'K4'),
        ('Filters', 'HP cutoff', 'HP peak', 'LP cutoff', 'LP peak'),
        ('01   Oscillator 1', 'Wave', 'Scale', 'Pulse width', 'Level'),
        ('02   Oscillator 2', 'Wave', 'Scale', 'Pitch interval', 'Level'),
        ('03   Pitch', 'Master tune', 'Glide', 'MG depth (Total)', 'EG1 depth (Ext)'),
        ('04   Filter modulation', 'HP from MG', 'HP from EG2', 'LP from MG', 'LP from EG2'),
        ('05   Envelope 1', 'Delay', 'Attack', 'Release', 'EG2 hold'),
        ('06   Envelope 2', 'Attack', 'Decay', 'Sustain', 'Release'),
        ('07   MG and ESP', 'MG rate', 'Shape', 'Input gain', 'Threshold'),
        ('08   ESP and filter', 'Low cut', 'High cut', 'CV adjust', 'Early or late model'),
    ])
    y += 6
    a = section(24, y, '06   Patch field    ·    SEQ opens the field', [
        ('SELECT', 'Turn left or right to choose a column.'),
        ('K1', 'Turn to move up or down a row.'),
        ('K2', 'Jump to the next connected input.'),
        ('K3', 'Cycle Patch, Probe and Routes.'),
        ('K4', 'Set the manual wheel position.'),
        ('SEL', 'Press at each jack to connect the two ends.'),
        ('LFO', 'Isolate the selected route.'),
        ('EDIT', 'Pull cable? SEL removes, HOME cancels.'),
        ('FX', 'Undo wiring. In Routes, redo (12 steps).'),
        ('SEQ', 'Request clear-all. Confirm with SEL.'),
        ('HOME', 'Cancel the pending operation.'),
    ])
    a = section(24, a, '07   I/O setup    ·    GLO opens setup', [
        ('SEL', 'Switch USB role. Use external power for host.'),
        ('EDIT', 'Feed USB audio to ESP in device mode.'),
        ('LFO', 'ESP: K1 gain, K2 low, K3 high, K4 threshold.'),
        ('ESP SELECT', 'Left: fast tracking. Right: smooth tracking.'),
    ])
    a = section(24, a, '08   Analog response    ·    FX from setup', [
        ('SEL', 'Toggle analog response.'),
        ('K1', 'Set oscillator character.'),
        ('K2', 'Set filter drive.'),
        ('K3', 'Set pitch drift.'),
        ('K4', 'Turn right to enable pot travel, left to disable.'),
        ('FX', 'Return to setup.'),
    ])
    b = section(305, y, '09   MIDI and clock    ·    GLO twice', [
        ('K1', 'Set input channel: omni or 1 to 16.'),
        ('K2', 'Choose internal, TRS or USB clock.'),
        ('K3', 'Set internal tempo: 20 to 300 BPM.'),
        ('K4', 'Set MG sync: free or 1/16 to one bar.'),
        ('SEL', 'Start or stop the internal clock.'),
        ('REC', 'Continue stopped internal transport.'),
        ('ENV', 'Toggle USB clock out while internal is stopped.'),
        ('FX', 'Toggle program changes.'),
        ('GLO', 'Return to setup.'),
    ])
    b = section(305, b, '10   Controller learn    ·    MIDI page', [
        ('SELECT', 'Choose the target parameter.'),
        ('EDIT', 'Arm or cancel learning.'),
        ('LFO', 'Clear the selected assignment.'),
        ('Allowed CC', '16-31, 75-79, 81-83, 85-90.'),
    ])
    b = section(305, b, '11   Incoming MIDI', [
        ('Notes', 'Play with pitch bend and sustain.'),
        ('CC 1', 'Manual wheel.'),
        ('CC 71', 'Low-pass peak.'),
        ('CC 74', 'Low-pass cutoff.'),
        ('CC 80', 'Manual switch.'),
        ('CC 0 = 0', 'PC 0-47: classic. 48-63: user. 64-78: racks.'),
        ('CC 0 = 1', 'PC 0-15: user slots only.'),
    ])
    y = max(a, b)
    text(28, y+7, 'GLO then ENV: K1 priority, K2 sustain, K3 clock loss, K4 boot sound. FX toggles USB CC feedback.', 8.5, 'hebo', TEAL)
    text(28, y+17, 'EDIT sends a USB patch. SEL arms receive. SAVE twice when quiet to store preferences. Back up first.', 8.5, 'hebo', TEAL)
    y += 22
    table((29, 157, 356, 573), [
        ('12   Patch jacks', 'Inputs   ·   One source per jack', 'Outputs   ·   Feed multiple inputs'),
        ('Pitch and keyboard', 'VCO12, VCO2, FREQ', 'KEY, GATE'),
        ('Signal path', 'EXT, HPF, LPF, GAIN', 'OUT'),
        ('Envelopes', 'TRIG (both), TRG1 (EG1 only)', 'EG1, REV1, REV2'),
        ('Modulation and noise', 'TOTAL', 'TRI, PULS, WHITE, PINK'),
        ('Manual controls', '-', 'WHEEL, SW'),
        ('Sample and hold', 'SAMP, CLOCK', 'HOLD'),
        ('Row 5 module', 'Columns 4-5: SIG, CTRL on MS-20', 'Column 6: VCA on MS-20'),
        ('External signal processor', 'INPUT', 'AMP, BAND, CV, ENV, TRIG (detector)'),
    ], 10.7)
    if y > 804:
        raise ValueError(f'Controls overflow the page: {y:.1f}')
    def footer(number):
        page.draw_line((24, 808), (571, 808), color=TEAL, width=.6)
        text(24, 822, 'AMASS-20   /   RACKS PREVIEW', 9, 'cobo', TEAL)
        text(284, 822, f'{number} / 3', 9, 'cobo', TEAL)
        text(375, 822, 'github.com/krachmaninoff/amass-20', 9, 'hebo', TEAL)
        page.insert_link({'kind':pdf.LINK_URI, 'from':pdf.Rect(371,810,571,828),
                          'uri':'https://github.com/krachmaninoff/amass-20'})

    footer(1)
    page = doc.new_page(width=595, height=842)
    bar(24, 19, 547, 43, INK)
    page.insert_image((36, 29, 220, 50), filename=str(ROOT/'docs/boot-logo.png'))
    text(36, 57, 'M-VAVE FM-1    PATCHBAY SYNTHS', 8, 'cobo', WHITE)
    text(245, 35, '16 SYNTHS   /   63 FACTORY SOUNDS', 11, 'cobo', AMBER)
    text(245, 51, 'F01-F48: MS-20. F49-F63: original racks inspired by the styles below.', 9, 'helv', WHITE)
    bar(24, 62, 547, 17, PALE)
    text(30, 73, 'Load a preset to hear its synth. To keep your own patch, press ARP then EDIT, turn PRESET and press SEL.', 8.6, 'hebo', TEAL)
    atlas = pdf.Pixmap(str(ROOT/'docs/patchbays.png'))
    assert atlas.width == atlas.height == 984
    for i, (name, accent, preset) in enumerate(rack_data()):
        x, y = 24 + 281*(i%2), 88 + 88*(i//2)
        basis, first, second = GUIDE[name]
        sx, sy = 248*(i%4), 248*(i//4)
        crop = pdf.Pixmap(pdf.csRGB, pdf.IRect(sx, sy, sx+240, sy+240), False)
        crop.copy(atlas, crop.irect)
        page.insert_image((x, y, x+80, y+80), pixmap=crop)
        bar(x+80, y, 186, 17, INK)
        text(x+86, y+12, name, 10.5, 'cobo', accent, x+145)
        text(x+261-pdf.get_text_length(preset,fontname='cobo',fontsize=8.5), y+12, preset, 8.5, 'cobo', WHITE, x+262)
        text(x+86, y+30, basis, 9, 'hebo', TEAL, x+266)
        lines = ['']
        for word in (first+' '+second).split():
            trial = (lines[-1]+' '+word).strip()
            if pdf.get_text_length(trial, fontsize=8.7) > 179:
                lines.append(word)
            else:
                lines[-1] = trial
        if len(lines)>4:
            raise ValueError(f'Too much text for {name}')
        for n,line in enumerate(lines):
            text(x+86, y+43+n*10.4, line, 8.7, end=x+266)
        page.draw_line((x+80,y+80),(x+266,y+80),color=PALE,width=1)
    text(28, 797, 'Same grid on every synth. Row 5 ends with the rack module. Editors: EDIT output, ENV stage and level, LFO cycle.', 8.5, 'hebo', TEAL)
    footer(2)
    page = doc.new_page(width=595, height=842)
    bar(24, 19, 547, 43, INK)
    page.insert_image((36, 29, 220, 50), filename=str(ROOT/'docs/boot-logo.png'))
    text(36, 57, 'M-VAVE FM-1    SOUND EDITORS', 8, 'cobo', WHITE)
    text(245, 35, 'ALGO   /   EIGHT SOUND PAGES', 11, 'cobo', AMBER)
    text(245, 51, 'Turn either way. The top counter wraps from 8/8 to 1/8.', 9, 'helv', WHITE)
    bar(24, 62, 547, 21, PALE)
    text(30, 76, 'From HOME: EDIT toggles 1/2, ENV toggles 5/6, LFO toggles 7/8. Hold FX while turning a knob for fine steps.', 9, 'hebo', TEAL)
    editors = [
        ('Oscillator 1', 'K1 Wave   K2 Scale   K3 Width   K4 Level',
         'Choose a waveform and octave. With pulse selected, turn Width to thin or thicken the tone. Level feeds the mixer.'),
        ('Oscillator 2', 'K1 Wave   K2 Scale   K3 Pitch   K4 Level',
         'Mix in the second voice. Tune it just off unison for slow beats, or up seven semitones for a fifth.'),
        ('Pitch control', 'K1 Tune   K2 Glide   K3 MG/T   K4 EG1/EXT',
         'Tune both oscillators. Glide slides between notes. Raise MG/T for vibrato or EG1/EXT for a pitch sweep.'),
        ('Filter modulation', 'K1 HP MG   K2 HP EG2   K3 LP MG   K4 LP EG2',
         'K1 and K2 move the high-pass cutoff. K3 and K4 move the low-pass cutoff. Try K4 with a short decay on page 6.'),
        ('EG1 and EG2 hold', 'K1 Delay   K2 Attack   K3 Release   K4 Hold 2',
         'Delay postpones EG1, Attack sets its rise and Release its fall. K4 belongs to EG2: it delays release after key-up.'),
        ('Envelope 2', 'K1 Attack   K2 Decay   K3 Sustain   K4 Release',
         'Shape loudness over a note. Lower Sustain and shorten Decay for a pluck. Watch the stage name and live level bar.'),
        ('Modulation and ESP', 'K1 MG rate   K2 Shape   K3 Amp   K4 Threshold',
         'Set modulation speed and skew. The marker tracks the cycle. Amp and Threshold set external signal gain and trigger level.'),
        ('ESP and filter type', 'K1 Low cut   K2 High cut   K3 CV adj   K4 Filter',
         'Narrow the external signal band and scale its pitch voltage. K4 switches the main filters between Early and Late.')]
    atlas = pdf.Pixmap(str(ROOT/'docs/algo.png'))
    assert (atlas.width, atlas.height)==(984,488)
    for i,(name,knobs,help_text) in enumerate(editors):
        x,y=24+281*(i%2),96+170*(i//2)
        heading(x,y,f'0{i+1}   {name}')
        sx,sy=248*(i%4),248*(i//4)
        crop=pdf.Pixmap(pdf.csRGB,pdf.IRect(sx,sy,sx+240,sy+240),False)
        crop.copy(atlas,crop.irect)
        page.insert_image((x,y+22,x+110,y+132),pixmap=crop)
        lines=['']
        for word in help_text.split():
            trial=(lines[-1]+' '+word).strip()
            if pdf.get_text_length(trial,fontsize=10)>144:
                lines.append(word)
            else:
                lines[-1]=trial
        assert len(lines)<=8
        for n,line in enumerate(lines):
            text(x+118,y+34+13*n,line,10,end=x+266)
        bar(x,y+138,266,19,PALE)
        text(x+5,y+151,knobs,9,'hebo',TEAL,x+264)
    text(28,790,'HOME returns to filters. SEQ opens the patch field. In Sounds, ALGO filters by category instead of changing pages.',9,'hebo',TEAL)
    footer(3)
    doc.save(DEST, garbage=4, deflate=True, no_new_id=True)
    doc.close()
    with pdf.open(DEST) as result:
        assert len(result)==3 and 'MIDI and clock' in result[0].get_text()
        assert len([im for im in result[2].get_images() if im[2:4]==(240,240)])==8
        assert all(name in result[2].get_text() for name,_,_ in editors)
        result[2].get_pixmap().save(ROOT/'build/cheat-sheet-editors.png')
        assert all(name in result[1].get_text() for name in GUIDE)
        assert len([im for im in result[1].get_images() if im[2:4]==(240,240)])==16
        (ROOT/'build').mkdir(exist_ok=True)
        result[0].get_pixmap(matrix=pdf.Matrix(1.7,1.7)).save(ROOT/'build/cheat-sheet-preview.png')
        result[1].get_pixmap(matrix=pdf.Matrix(1.7,1.7)).save(ROOT/'build/cheat-sheet-racks.png')
    print(DEST, DEST.stat().st_size, 'bytes')


if __name__ == '__main__':
    build()
