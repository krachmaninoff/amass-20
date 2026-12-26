#include "engine.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NDEBUG
#error Enable assertions for the engine fixtures
#endif

#define RATE (24000000.f / 544)
static Engine e, reference;
static uint32_t now;
static int32_t audio[2 * 256];

static void reset(void)
{
    engine_init(&e, RATE);
    now = UINT32_MAX - 1000;
}

static uint32_t packet(unsigned status, unsigned a, unsigned b)
{
    uint32_t word = midi_usb_encode((MidiEvent){MIDI_LOCAL, status, a, b}, 0);
    assert(word);
    return word;
}

static void send(MidiPort p, unsigned status, unsigned a, unsigned b)
{
    engine_packet(&e, p, packet(status, a, b), now);
}

static int render(unsigned frames)
{
    assert(frames <= 256);
    memset(audio, 0x55, sizeof audio);
    engine_render(&e, audio, NULL, frames, 4096, now);
    now += 544 * frames;
    int peak = 0;
    for (unsigned i = 0; i < frames; ++i) {
        int32_t x = audio[2*i];
        assert(x == audio[2*i+1] && x >= -8388608 && x < 8388608);
        if (abs(x) > peak) peak = abs(x);
    }
    if (frames < 256) assert(audio[2*frames] == 0x55555555);
    assert(isfinite(e.voice.dc));
    return peak;
}

static void timing(void)
{
    reset();
    engine_packet(&e, MIDI_TRS, packet(0x80, 60, 0), now + 8*544);
    engine_packet(&e, MIDI_TRS, packet(0x90, 60, 1), now + 2*544 + 1);
    engine_packet(&e, MIDI_TRS, packet(0x90, 70, 1), now - 1);
    send(MIDI_TRS, 0x90, 70, 0);
    assert(!render(3) && !e.voice.gate && e.late == 1);
    render(5);
    assert(e.voice.gate && e.note == 60);
    render(1);
    assert(!e.voice.gate && e.count == 0);

    /* A block split cannot change any rendered word at the exact rate. */
    reset();
    for (unsigned i = 0; i < 32; ++i)
        engine_packet(&e, MIDI_TRS, packet(0x90, 48+i, 64), now + i*4027);
    reference = e;
    int32_t whole[512];
    engine_render(&reference, whole, NULL, 256, 4096, now);
    for (unsigned pos = 0; pos < 256;) {
        unsigned n = 1 + (pos % 17);
        if (n > 256-pos) n = 256-pos;
        render(n);
        assert(!memcmp(audio, whole + pos*2, 2*n*sizeof *audio));
        pos += n;
    }
    assert(e.note == 79 && !e.late);
    engine_init(&e, 48000);
    engine_packet(&e, MIDI_TRS, packet(0x90, 0, 64), 1000);
    engine_render(&e, audio, NULL, 2, 0, 0);
    assert(!e.voice.gate);
    engine_render(&e, audio, NULL, 1, 0, 1000);
    assert(e.voice.gate);
}

static void ownership(MidiPort usb)
{
    reset();
    assert(midi_usb_select(&e.midi, usb, 0));
    assert(midi_channel(&e.midi, 2));
    engine_key(&e, MIDI_KEYS, 127);
    engine_key(&e, 0, 60);
    send(usb == MIDI_USB_HOST ? MIDI_USB_DEVICE : MIDI_USB_HOST, 0x91, 126, 40);
    send(usb, 0x90, 127, 40);
    engine_packet(&e, usb, 0x40409108, now); /* wrong CIN */
    send(usb, 0x91, 69, 1);
    send(usb, 0xe1, 0, 0);
    send(usb, 0xb1, 64, 127);
    send(usb, 0x91, 69, 0);
    render(128);
    assert(fabsf(e.voice.freq1 - 391.995f) < .01f);
    engine_key(&e, 1, 69);
    render(1);
    assert(e.voice.freq1 == 440);
    engine_key(&e, 1, -1);
    send(MIDI_TRS, 0x91, 69, 127);
    render(1);
    assert(e.voice.freq1 == 440);
    engine_disconnect(&e, MIDI_TRS);
    render(1);
    assert(e.voice.freq1 < 392 && e.voice.gate);
    send(usb, 0xb1, 64, 0);
    render(1);
    assert(e.note == 60);
    send(usb, 0x91, 81, 127);
    render(1);
    send(usb, 0xb1, 120, 0);
    render(1);
    assert(e.note == 60 && !e.muted);
    send(usb, 0x91, 78, 64);
    send(MIDI_TRS, 0x91, 66, 64);
    engine_disconnect(&e, usb);
    render(1);
    assert(e.note == 66);
    engine_key(&e, 0, -1);
    engine_disconnect(&e, MIDI_TRS);
    assert(!render(256) && !e.voice.gate && e.muted);
}

static void modulation(void)
{
    reset();
    engine_manual(&e, -2, true);
    send(MIDI_USB_DEVICE, 0xb0, 1, 127);
    send(MIDI_TRS, 0xb3, 80, 64);
    send(MIDI_TRS, 0xb3, 71, 127);
    send(MIDI_TRS, 0xb3, 74, 0);
    render(1);
    assert(e.voice.volts[WHEEL] == 3 && e.voice.volts[SWITCH] == 0);
    assert(e.voice.sound.filters.lp_peak == 1 && e.voice.sound.filters.lp_hz == 50);
    engine_manual(&e, NAN, false);
    send(MIDI_USB_DEVICE, 0xb0, 121, 0);
    render(1);
    assert(e.voice.volts[WHEEL] == 0 && e.voice.volts[SWITCH] == 0);
    send(MIDI_TRS, 0xb3, 80, 63);
    render(1);
    assert(e.voice.volts[SWITCH] == 5);
}

static void switch_roles(void)
{
    reset();
    send(MIDI_USB_DEVICE, 0x90, 81, 64);
    send(MIDI_USB_DEVICE, 0xb0, 80, 127);
    render(128);
    assert(e.note == 81 && e.voice.volts[SWITCH] == 0);
    engine_packet(&e, MIDI_USB_DEVICE, packet(0x90, 100, 64), now + 544*2);
    send(MIDI_TRS, 0x90, 57, 64);
    engine_disconnect(&e, MIDI_USB_DEVICE);
    assert(midi_usb_select(&e.midi, MIDI_USB_HOST, 3));
    send(MIDI_USB_HOST, 0x90, 111, 64); /* cable zero */
    render(1);
    assert(e.note == 57 && e.voice.volts[SWITCH] == 5);
    engine_packet(&e, MIDI_USB_HOST, packet(0x90, 60, 64) | 0x30, now);
    render(1);
    assert(e.note == 60);
    engine_disconnect(&e, MIDI_USB_HOST);
    assert(midi_usb_select(&e.midi, MIDI_USB_DEVICE, 0));
    render(64);
    assert(e.note == 57 && !e.count); /* no stale event from old session */
}

static void panic_and_loss(void)
{
    reset();
    Sound s = initial_sound();
    s.cables.from[INITIAL] = INV1;
    engine_sound(&e, &s);
    assert(render(256) > 10000); /* autonomous drone */
    engine_key(&e, 2, 69);
    engine_manual(&e, 5, true);
    send(MIDI_TRS, 0x90, 100, 1);
    s.filters.model = PANEL_BUFFERED;
    engine_sound(&e, &s);
    render(8);
    send(MIDI_USB_DEVICE, 0x90, 127, 1);
    engine_panic(&e);
    assert(midi_highest(&e.midi) == -1 && !e.voice.gate && !e.count);
    engine_key(&e, 2, -1);
    engine_sound(&e, &s);
    send(MIDI_TRS, 0x90, 36, 0);
    assert(!render(256) && !render(256));
    send(MIDI_TRS, 0x90, 36, 1);
    assert(render(256) > 10000 && e.voice.volts[SWITCH] == 5 && e.voice.volts[WHEEL] == 0);
    send(MIDI_TRS, 0xb0, 120, 0);
    assert(!render(256));
    engine_key(&e, 1, 45);
    assert(render(256));
    engine_disconnect(&e, MIDI_LOCAL);
    assert(!render(256));

    send(MIDI_TRS, 0x90, 57, 127);
    send(MIDI_TRS, 0xfe, 0, 0);
    send(MIDI_TRS, 0xb0, 1, 127);
    assert(render(256));
    for (int i = 0; i < 52; ++i) render(256);
    assert(e.muted && !e.midi_wheel && !render(256));
    send(MIDI_TRS, 0x90, 57, 127);
    render(128);
    send(MIDI_TRS, 0xff, 0, 0);
    assert(!render(256));

    send(MIDI_TRS, 0x90, 57, 127);
    render(128);
    for (unsigned i = 0; i < ENGINE_PACKETS; ++i) send(MIDI_TRS, 0x90, i, 1);
    send(MIDI_TRS, 0x80, 57, 0);
    assert(e.overflows == 1 && !render(256) && e.muted);
}

static void clocks(void)
{
    reset();
    engine_panic(&e);
    assert(midi_transport(&e.midi, 0xfa, 0, now));
    for (int i = 0; i < 100; ++i) assert(!render(256));
    assert(e.master_ticks == 28 && e.midi.clock.position == 28);
    assert(midi_clock_select(&e.midi, MIDI_TRS));
    send(MIDI_TRS, 0xf2, 32, 0);
    send(MIDI_TRS, 0xfb, 0, 0);
    uint32_t start = now;
    for (unsigned i = 0; i < 14; ++i)
        engine_packet(&e, MIDI_TRS, packet(0xf8, 0, 0), start + i*500000);
    for (int i = 0; i < 48; ++i) render(256);
    assert(e.midi.clock.position == 206 && e.midi.clock.locked);
    assert(e.midi.clock.period_t24 == 500000 && e.master_ticks == 28);
    for (int i = 0; i < 48; ++i) render(256);
    assert(e.midi.clock.lost && !e.midi.clock.running);
    reset();
    engine_routing(&e,0,MIDI_TRS,120,24);
    engine_options(&e,false,false,true);
    send(MIDI_TRS,0xfa,0,0);
    for (unsigned i=0;i<14;++i) engine_packet(&e,MIDI_TRS,packet(0xf8,0,0),now+i*500000);
    for (int i=0;i<100;++i) render(256);
    assert(e.recovering && e.midi.clock.lost && !e.midi.clock.running);
    uint32_t phase=e.voice.mg;
    render(256); assert(e.voice.mg!=phase);
    send(MIDI_TRS,0xfc,0,0); render(256);
    phase=e.voice.mg; render(256); assert(e.voice.mg==phase && !e.recovering);
}

static void levels(void)
{
    reset();
    audio[0] = -8388608;
    audio[1] = 4194304;
    engine_render(&e, audio, audio, 1, 4096, 0);
    assert(!audio[0] && !audio[1] && e.voice.volts[AMP] == -.5f);
    engine_key(&e, 0, 69);
    assert(render(256));
    assert(!e.voice.volts[AMP]);
    reference = e;
    int32_t half[512];
    engine_render(&reference, half, NULL, 256, 2048, now);
    render(256);
    for (unsigned i = 2*ENGINE_FADE; i < 512; ++i) assert(half[i] == audio[i]/2);
    engine_render(&e, audio, NULL, 256, 0, now);
    for (unsigned i = 0; i < 512; ++i) assert(!audio[i]);
}

static void changes(void)
{
    reset();
    engine_key(&e, 0, 69);
    render(256);
    Sound s = e.target;
    s.filters.model = PANEL_BUFFERED;
    s.mix1 = s.mix2 = 0;
    s.cables.from[TRIG] = SWITCH;
    s.release2 = 0;
    Voice abrupt = e.voice;
    abrupt.sound = s;
    reference = e;
    int32_t baseline[512];
    engine_render(&reference, baseline, NULL, 256, 4096, now);
    engine_sound(&e, &s);
    render(256);
    assert(audio[0] == baseline[0] && e.voice.gate && !e.voice.b.gate);
    /* A hard VCA closure and the uninterrupted note bound the transition.
     * The new route must not take over early or fall outside the blend. */
    int worst = 0;
    for (unsigned i = 0; i < 256; ++i) {
        int direct = (int)(voice_sample(&abrupt, 0, false, 0) * 8388608.f);
        int distance = abs(direct - baseline[i*2]);
        int d = abs(audio[i*2] - baseline[i*2]);
        if (i < ENGINE_FADE) {
            assert(d <= 3 + (int)(distance*i / ENGINE_FADE));
            assert(abs(audio[i*2] - direct) <= 3 +
                   (int)(distance*(ENGINE_FADE-i) / ENGINE_FADE));
        } else assert(audio[i*2] == direct);
        if (d > worst) worst = d;
    }
    assert(worst > 10000);
    assert(!e.fade);
    s = initial_sound();
    s.filters.hp_peak = s.filters.lp_peak = 1;
    s.cables.from[ESP_IN] = AUDIO_OUT;
    s.cables.from[AUDIO_IN] = AMP;
    int peak = 0;
    for (unsigned i = 0; i < 2048; ++i) {
        s.filters.model = i & 1 ? PANEL_BUFFERED : PANEL_LOADED;
        s.wave1 = (i >> 1) & 3;
        s.wave2 = 3;
        s.cables.from[LP_CV] = i & 1 ? PINK : NORMAL;
        engine_sound(&e, &s);
        int p = render(13);
        assert(e.voice.gate && isfinite(e.voice.volts[AUDIO_OUT]));
        if (p > peak) peak = p;
    }
    render(256);
    assert(!e.fade && !e.pending && e.voice.sound.filters.model == PANEL_BUFFERED);
    assert(e.voice.sound.cables.from[LP_CV] == PINK && e.voice.sound.wave1 == 3);
    assert(peak > 10000 && peak <= 5452596);
    printf("swap stress peak %d Q23\n", peak);
    s.wave1 = 1;
    s.hold = NAN;
    engine_sound(&e, &s);
    s.hold = 0;
    s.cables.from[TRIG] = JACK_COUNT;
    engine_sound(&e, &s);
    assert(e.invalid_sounds == 2 && e.target.wave1 == 3);
}

int main(void)
{
    timing();
    ownership(MIDI_USB_DEVICE);
    ownership(MIDI_USB_HOST);
    switch_roles();
    modulation();
    panic_and_loss();
    clocks();
    levels();
    changes();
    printf("engine: PASS, %zu bytes\n", sizeof e);
    return 0;
}
