"""Local AMASS-20 control and sound bench. --test uses neither window nor audio device."""
import ctypes as ct
from pathlib import Path
import sys
import tempfile
import wave
import records

from check import CORE, OUT, ROOT, build

lib = ct.CDLL(str(build('instrument', [*CORE, 'host/instrument.c'], shared=True)))
for name in ('audio','screen','note','reset','action','move_focus','turn','manual','panic',
             'desk_open','desk_browse','desk_edit','desk_cancel','desk_disarm','intro','desk_group','desk_trace','desk_isolate'):
    getattr(lib, name).restype = None
lib.desk_name.restype=ct.c_char_p
lib.rack_name.restype=ct.c_char_p
lib.reset()
pixels = (ct.c_uint16 * (240 * 240))()
samples = (ct.c_int16 * 512)()
PATCH, PULL, CANCEL, UNDO, CLEAR, PAGE, TRACE, MODEL = range(8)


def block():
    lib.audio(samples, len(samples))
    return bytes(samples)


def bank_fixture(path):
    lib.reset()
    bank=records.BankFile(lib,path)
    assert not bank.warning and not lib.desk_dirty()
    # Connect two leads through the patch field, then move a filter target.
    for x,y in [(139,129),(22,160),(100,160),(100,67)]:
        assert lib.point(x,y)
        lib.action(PATCH)
    assert lib.desk_dirty()
    assert lib.choose_rack(1)
    lib.turn(3,5,0)
    lib.action(MODEL)
    edited=records.encode(lib)
    assert sum(bool(j) for j in edited[-19:-4])==2
    lib.desk_open(1)
    lib.desk_edit(0,1)
    lib.desk_edit(1,1)
    lib.desk_browse(1)  # U02, draft follows the destination
    lib.screen(pixels)
    editor=bytes(pixels)
    assert bank.confirm()==2 and not lib.desk_dirty() and not lib.desk_mode()
    assert lib.desk_name()==b'JOITIAL' and records.encode(lib)==edited
    first=path.read_bytes()
    assert len(first)==lib.desk_bytes()
    lib.action(PULL)
    lib.action(PATCH)
    changed=records.encode(lib)
    assert edited!=changed and lib.desk_dirty()
    lib.desk_open(0)
    lib.screen(pixels)
    assert bytes(pixels)!=editor
    lib.note(0,57)
    for _ in range(12):
        block()
    assert max(map(abs,samples))>500
    lib.action(PATCH)
    lib.turn(1,10,0)
    assert not bank.confirm() and records.encode(lib)==changed
    lib.desk_cancel()
    assert lib.desk_dirty() and records.encode(lib)==changed
    lib.desk_open(0)
    assert not bank.confirm() and bank.confirm()==1 and records.encode(lib)==edited
    block()
    assert max(map(abs,samples))>500
    lib.note(0,-1)

    # A stale writer lock must leave the known-good bank and edits intact.
    lib.turn(1,2,0)
    revised=records.encode(lib)
    lib.desk_open(1)
    lib.desk_edit(0,1)
    lock=path.with_name(path.name+'.tmp')
    lock.write_bytes(b'interrupted')
    assert not bank.confirm() and not bank.confirm() and bank.error
    assert lib.desk_dirty() and lock.read_bytes()==b'interrupted' and path.read_bytes()==first
    lock.unlink()
    assert not bank.confirm() and bank.confirm()==2
    assert bank.backup.read_bytes()==first and path.read_bytes()!=first

    # Fresh C state and storage owner: recall through the same SEL path.
    lib.reset()
    bank=records.BankFile(lib,path)
    lib.desk_open(0)
    lib.desk_browse(-1)  # F01 -> only occupied user slot, U02
    assert bank.confirm()==1 and lib.desk_name()==b'KOITIAL'
    assert records.encode(lib)==revised
    path.write_bytes(b'torn')
    lib.desk_open(1)
    assert not bank.confirm() and not bank.confirm() and bank.error
    assert path.read_bytes()==b'torn' and bank.backup.read_bytes()==first
    lib.reset()
    bank=records.BankFile(lib,path)
    assert bank.warning
    lib.desk_open(0)
    lib.desk_browse(-1)
    assert bank.confirm()==1 and records.encode(lib)==edited
    assert lib.choose_rack(2)
    records.restore(lib,edited)
    assert lib.current_rack()==1 and records.encode(lib)==edited
    lib.desk_open(1)
    assert not bank.confirm() and not bank.confirm() and bank.error
    assert path.read_bytes()==b'torn' and bank.backup.read_bytes()==first
    print('Library: live notes, edited cables, rename, discard/overwrite, restart and backup recovery passed')


def fixture(directory):
    # Wire pink -> sample, pulse -> clock, held sample -> LP while playing A3.
    lib.note(0, 57)
    with wave.open(str(OUT / 'rewire.wav'), 'wb') as out:
        out.setparams((1,2,44100,0,'NONE',''))
        for i in range(430):
            if i == 86:
                for x,y in [(139,129),(22,160),(61,129),(61,160),(100,160),(100,67)]:
                    assert lib.point(x,y)
                    lib.action(PATCH)
                lib.screen(pixels)
                (OUT / 'live.rgb565').write_bytes(bytes(pixels))
                patched=records.encode(lib)
            if i == 300:
                lib.action(PULL)
                lib.action(PATCH)
            if i == 380:
                lib.note(0,-1)
            out.writeframesraw(block())
            if i == 50:
                assert max(samples)>500
        assert max(map(abs,samples))<5
    records.verify(lib,patched,directory/'test-patch.am20')
    lib.note(0,57)
    for page in range(8):
        lib.action(8)
        if not page:
            block()
            lib.screen(pixels)
            (OUT/'osc.rgb565').write_bytes(bytes(pixels))
        for knob in range(1,5):
            for delta in (-99999,99999):
                lib.turn(knob,delta,0)
                block()
                lib.screen(pixels)
                records.restore(lib,records.encode(lib))
    print('Patch roundtrip, corruption rejection and eight edit pages passed')
    bank_fixture(directory/'user.am20bank')
    print('Host event loop fixture:', OUT / 'rewire.wav')


def play(directory,smoke=False):
    bank=records.BankFile(lib,directory/'user.am20bank')
    if smoke:
        import os
        os.environ.update(SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy')
    import pygame as pg
    pg.mixer.pre_init(44100,-16,1,512,allowedchanges=0)
    pg.init()
    if pg.mixer.get_init() != (44100,-16,1):
        raise RuntimeError('A 44.1 kHz mono playback device is required')
    channel=pg.mixer.Channel(0)
    window=pg.display.set_mode((720,720))
    surface=pg.Surface((240,240),depth=16,masks=(0xf800,0x07e0,0x001f,0))
    keys='awsedftgyhujkolp'
    moves={pg.K_LEFT:(-1,0),pg.K_RIGHT:(1,0),pg.K_UP:(0,-1),pg.K_DOWN:(0,1)}
    actions={pg.K_RETURN:PATCH,pg.K_DELETE:PULL,pg.K_ESCAPE:CANCEL,pg.K_BACKSPACE:UNDO,
             pg.K_F8:CLEAR,pg.K_TAB:PAGE,pg.K_F2:TRACE,pg.K_F3:MODEL,pg.K_F4:10,pg.K_F10:11,
             pg.K_PAGEDOWN:8,pg.K_PAGEUP:9}
    wheel=0
    pressed=muted=filters=False
    path=(directory if smoke else OUT)/'user.am20'
    confirm=None
    status=bank.warning
    closing=False
    drag=0
    knob=3
    dirty=True
    started=pg.time.get_ticks()
    intro_ms=lib.intro_duration()
    frame_ms=lib.intro_interval()
    last_intro=-frame_ms
    intro=not smoke
    clock=pg.time.Clock()
    frames=0
    while True:
        if smoke:
            script=[pg.K_a,pg.K_RETURN,pg.K_DOWN,pg.K_LEFT,pg.K_RETURN,pg.K_F2,
                    pg.K_TAB,pg.K_EQUALS,pg.K_PAGEDOWN,pg.K_PAGEUP,pg.K_TAB,
                    pg.K_F7,pg.K_RIGHT,pg.K_EQUALS,pg.K_RETURN,
                    pg.K_F6,pg.K_UP,pg.K_s,pg.K_ESCAPE,pg.K_F3,pg.K_F6,
                    pg.K_RETURN,pg.K_RETURN,pg.K_F7,pg.K_RETURN,pg.K_RETURN,
                    pg.K_F5,pg.K_F5,pg.K_F9,pg.K_F9,pg.K_F12]
            if frames==len(script):
                assert muted and not filters
                assert not lib.desk_mode() and not lib.desk_dirty()
                assert bank.backup.exists() and path.read_bytes()==records.encode(lib)
                assert lib.desk_name()==b'user.am20'
                pg.quit()
                print('SDL dummy display, mixer, library and single-slot key dispatch passed')
                return
            pg.event.post(pg.event.Event(pg.KEYDOWN,key=script[frames],mod=0))
            frames+=1
        confirmed=False
        for event in pg.event.get():
            if event.type in (pg.KEYDOWN,pg.MOUSEBUTTONDOWN,pg.MOUSEWHEEL):
                intro=False
            dirty=True
            if event.type==pg.QUIT:
                if not closing and (lib.desk_dirty() or lib.desk_mode()==2):
                    closing=True
                    confirm=None
                    lib.desk_disarm()
                    status='Close again to discard edits; Esc to stay'
                    continue
                pg.quit()
                return
            if closing and event.type==pg.KEYDOWN and event.key==pg.K_ESCAPE:
                closing=False
                status=''
                continue
            if event.type in (pg.KEYDOWN,pg.MOUSEBUTTONDOWN,pg.MOUSEWHEEL):
                closing=False
                if event.type!=pg.KEYDOWN or event.key!=confirm:
                    confirm=None
                    status=''
            if event.type==pg.WINDOWFOCUSLOST or (event.type==pg.KEYDOWN and event.key==pg.K_F12):
                confirm=None
                lib.desk_disarm()
                lib.panic()
                channel.stop()
                muted=True
                wheel=drag=0
                pressed=False
            elif event.type in (pg.KEYDOWN,pg.KEYUP):
                down=event.type==pg.KEYDOWN
                key=event.key
                name=pg.key.name(key)
                if len(name)==1 and name in keys:
                    i=keys.index(name)
                    if down:
                        muted=False
                    lib.note(i,48+i if down else -1)
                elif key==pg.K_SPACE:
                    pressed=down
                elif down and key in (pg.K_LEFTBRACKET,pg.K_RIGHTBRACKET,pg.K_BACKSLASH):
                    wheel=0 if key==pg.K_BACKSLASH else max(-100,min(100,wheel+(10 if key==pg.K_RIGHTBRACKET else -10)))
                elif down and key in (pg.K_F6,pg.K_F7):
                    drag=0
                    lib.desk_open(key==pg.K_F7)
                elif down and lib.desk_mode():
                    if key==pg.K_F11 or (key in (pg.K_ESCAPE,pg.K_HOME) and lib.desk_synths()):
                        lib.desk_tab()
                    elif key==pg.K_F1:
                        lib.desk_all()
                    elif key in (pg.K_F3,pg.K_F4) and lib.desk_mode()==1:
                        lib.desk_engine(1 if key==pg.K_F4 else -1)
                    elif key in (pg.K_ESCAPE,pg.K_HOME):
                        lib.desk_cancel()
                    elif key==pg.K_TAB:
                        lib.desk_trace(0)
                    elif key==pg.K_F2:
                        lib.desk_isolate()
                    elif key in (pg.K_PAGEUP,pg.K_PAGEDOWN):
                        lib.desk_group(1 if key==pg.K_PAGEDOWN else -1)
                    elif key in (pg.K_UP,pg.K_DOWN):
                        lib.desk_browse(1 if key==pg.K_DOWN else -1)
                    elif key in (pg.K_LEFT,pg.K_RIGHT):
                        direction=1 if key==pg.K_RIGHT else -1
                        if lib.desk_mode()==1:
                            lib.desk_trace(direction)
                        else:
                            lib.desk_edit(direction,0)
                    elif key in (pg.K_MINUS,pg.K_EQUALS):
                        delta=1 if key==pg.K_EQUALS else -1
                        if lib.desk_mode()==1:
                            lib.desk_filter(delta)
                        else:
                            lib.desk_edit(0,delta)
                    elif key==pg.K_RETURN and not confirmed:
                        # Render the pending question before a second SEL can commit.
                        confirmed=True
                        result=bank.confirm()
                        if result in (1,3):
                            filters=False
                        status=bank.error or ('Synth changed' if result==3 else 'Loaded' if result==1 else 'Saved' if result==2 else '')
                elif down and key==pg.K_F11:
                    step=-1 if event.mod & pg.KMOD_SHIFT else 1
                    if lib.choose_rack((lib.current_rack()+step)%16):
                        status='Rack: '+lib.rack_name(lib.current_rack()).decode('ascii')
                    else:
                        status='Finish the cable first'
                elif down and key in (pg.K_F5,pg.K_F9):
                    if key!=confirm:
                        confirm=key
                        status='F5 again: overwrite patch' if key==pg.K_F5 else 'F9 again: discard edits and recall'
                    else:
                        confirm=None
                        try:
                            if key==pg.K_F5:
                                records.save(lib,path)
                                status='Saved user.am20'
                            else:
                                with path.open('rb') as f:
                                    records.restore(lib,f.read(records.RECORD.size+5))
                                status='Loaded user.am20'
                        except (OSError,ValueError) as err:
                            status=str(err)
                elif down and key in actions:
                    if key in (pg.K_TAB,pg.K_PAGEDOWN,pg.K_PAGEUP):
                        filters=not filters if key==pg.K_TAB else True
                        drag=0
                    lib.action(actions[key])
                elif down and key in moves:
                    lib.move_focus(*moves[key])
                elif down and pg.K_1<=key<=pg.K_4:
                    knob=key-pg.K_0
                elif down and key in (pg.K_MINUS,pg.K_EQUALS):
                    lib.turn(knob,1 if key==pg.K_EQUALS else -1,event.mod & pg.KMOD_SHIFT)
                lib.manual(wheel,pressed)
            elif event.type==pg.MOUSEWHEEL and lib.desk_mode():
                if lib.desk_mode()==2 and pg.key.get_mods() & pg.KMOD_SHIFT:
                    lib.desk_edit(0,event.y)
                else:
                    lib.desk_browse(-event.y)
            elif event.type==pg.MOUSEWHEEL:
                lib.turn(1+pg.mouse.get_pos()[0]//180 if filters else knob,event.y,pg.key.get_mods() & pg.KMOD_SHIFT)
            elif not filters and event.type in (pg.MOUSEBUTTONDOWN,pg.MOUSEBUTTONUP,pg.MOUSEMOTION):
                if event.type==pg.MOUSEMOTION and not drag:
                    continue
                j=lib.point(event.pos[0]//3,event.pos[1]//3)
                if event.type==pg.MOUSEBUTTONDOWN and j:
                    if event.button==1:
                        drag=j
                        lib.action(PATCH)
                    elif event.button==3:
                        lib.action(PULL)
                elif event.type==pg.MOUSEBUTTONUP and event.button==1:
                    if drag and j and j!=drag:
                        lib.action(PATCH)
                    drag=0
        if not muted and channel.get_queue() is None:
            channel.queue(pg.mixer.Sound(buffer=block()))
        elapsed=pg.time.get_ticks()-started
        if intro and elapsed>=intro_ms:
            intro=False
            dirty=True
        if dirty or (intro and elapsed-last_intro>=frame_ms) or (filters and not lib.desk_mode() and frames%8==0):
            if intro:
                lib.intro(pixels,elapsed)
                last_intro=elapsed
            else:
                lib.screen(pixels)
            ct.memmove(surface._pixels_address,pixels,ct.sizeof(pixels))
            pg.transform.scale(surface.convert(window),(720,720),window)
            mode=lib.desk_mode()
            title=lib.desk_name().decode('ascii')+(' *' if lib.desk_dirty() else '')
            flags=lib.analog_status()
            title+=('  ANALOG' if flags&1 else '')+('  POT' if flags&2 else '')
            hint=('Up/Down slot   Left/Right cursor   -/= char   Enter OK   Esc cancel' if mode==2 else
                  'Up/Down slot   Enter load   F7 save   Esc cancel' if mode else
                  f'K{knob}  {wheel/20:+.1f} V   Tab patch/filter   PgDn edit   F6 load   F7 save   F12 panic')
            pg.display.set_caption(f'AMASS-20  |  {title}  |  '+('MUTED  |  ' if muted else '')+
                                   (status or bank.warning or hint))
            pg.display.flip()
            dirty=False
        if not smoke:
            frames+=1
        clock.tick(240)


if __name__=='__main__':
    if '--test' in sys.argv or '--smoke' in sys.argv:
        with tempfile.TemporaryDirectory(dir=OUT) as sandbox:
            if '--test' in sys.argv:
                fixture(Path(sandbox))
            else:
                play(Path(sandbox),smoke=True)
    else:
        play(ROOT/'presets')
