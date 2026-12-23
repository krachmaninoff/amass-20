#include "midi.h"

#undef NDEBUG /* Zig cc defines this at -O2; keep every fixture active. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t tx(unsigned status, unsigned a, unsigned b)
{
    return midi_usb_encode((MidiEvent){MIDI_LOCAL, status, a, b}, 0);
}

static void codec(MidiPort port)
{
    Midi m;
    midi_init(&m);
    assert(midi_usb_select(&m, port, 0));
    assert(tx(0x9f, 60, 127) == 0x7f3c9f09u);
    assert(tx(0xc0, 3, 0) == 0x0003c00cu);
    assert(tx(0xf2, 1, 2) == 0x0201f203u);
    for (unsigned s = 0x80; s < 0xf0; ++s) {
        for (unsigned a = 0; a < 128; ++a) {
            unsigned b = (s >= 0xc0 && s < 0xe0) ? 0 : 127 - a;
            uint32_t p = tx(s, a, b);
            assert((p & 255) == s / 16);
            MidiEvent e = midi_packet(&m, port, p, 0);
            assert(e.port == port && e.status == s && e.d1 == a && e.d2 == b);
            assert(!midi_usb_encode(e, 0));
        }
    }
    for (unsigned spp = 0; spp <= 16383; ++spp) {
        assert(midi_clock_select(&m, port));
        MidiEvent e = midi_packet(&m, port, tx(0xf2, spp % 128, spp / 128), 0);
        assert(e.status == 0xf2 && m.clock.position == spp * 6);
        assert(!midi_usb_encode(e, 0));
    }
    const unsigned rt[] = {0xf8, 0xfa, 0xfb, 0xfc, 0xfe, 0xff};
    for (unsigned i = 0; i < sizeof rt / sizeof *rt; ++i) {
        uint32_t p = tx(rt[i], 0, 0);
        assert(p == (rt[i] << 8) + 15);
        MidiEvent e = midi_packet(&m, port, p, 0);
        assert(e.status == rt[i] && !midi_usb_encode(e, 0));
    }
    assert(!tx(0x7f, 0, 0) && !tx(0xf0, 1, 2) && !tx(0xf9, 0, 0));
    assert(!tx(0xfc, 1, 0) && !tx(0x82, 128, 1) && !tx(0xd0, 1, 1));
    assert(!midi_usb_encode((MidiEvent){MIDI_LOCAL,0x90,1,1}, 16));
    midi_panic(&m);
    Midi before;
    memcpy(&before, &m, sizeof m);
    const uint32_t bad[] = {0, 0x7f3c9008, 0x7f809009, 0x803c9009, 0x0001f80f,
                            0xf8f, 0x90, 0x7f3c9019, 0xf205, 0xf20300, 0x8080f203,
                            0x0102d00d, 0x90900904, 0x7f3c9000, 0x7f3c900f, 0xf70f};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i)
        assert(!midi_packet(&m, port, bad[i], 10).status);
    assert(!midi_packet(&m, MIDI_LOCAL, tx(0x90, 72, 1), 0).status);
    assert(!midi_usb_select(&m, MIDI_TRS, 0) && !midi_usb_select(&m, port, 16));
    assert(memcmp(&before, &m, sizeof m) == 0);
}

static void ownership(void)
{
    Midi m;
    midi_init(&m);
    assert(midi_highest(&m) == -1);
    assert(!midi_key(&m, 27, 60) && !midi_key(&m, 0, 128) && !midi_key(&m, 0, -2));
    for (int i = 0; i < 128; ++i) {
        assert(midi_key(&m, 0, i));
        assert(midi_highest(&m) == i);
        midi_packet(&m, MIDI_USB_DEVICE, tx(0x90, i, 1), 0);
        midi_packet(&m, MIDI_TRS, tx(0x9f, i, 1), 0);
        midi_packet(&m, MIDI_TRS, tx(0x9f, i, 127), 0);
    }
    assert(midi_key(&m, 0, -1));
    for (int i = 127; i >= 0; --i) {
        midi_packet(&m, MIDI_USB_DEVICE, tx(0x80, i, 64), 0);
        assert(midi_highest(&m) == i);
        midi_packet(&m, MIDI_TRS, tx(0x9f, i, 0), 0);
        assert(midi_highest(&m) == i - 1);
    }
    midi_key(&m, 26, 60);
    midi_key(&m, 0, 60);
    midi_key(&m, 26, -1);
    assert(midi_highest(&m) == 60);
    midi_packet(&m, MIDI_TRS, tx(0x90, 72, 1), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0x90, 76, 80), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0x91, 76, 80), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xb0, 64, 64), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0x90, 76, 0), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xb0, 64, 63), 0);
    assert(midi_highest(&m) == 76); /* channel 2 still down */
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xb1, 64, 127), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xb1, 123, 0), 0);
    assert(midi_highest(&m) == 76);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xb1, 120, 0), 0);
    assert(midi_highest(&m) == 72);
    midi_packet(&m, MIDI_TRS, tx(0xe0, 127, 127), 0);
    assert(m.trs.ch[0].bend == 8191);
    midi_packet(&m, MIDI_TRS, tx(0xe0, 0, 0), 0);
    assert(m.trs.ch[0].bend == -8192);
    midi_packet(&m, MIDI_TRS, tx(0xb0, 64, 127), 0);
    midi_packet(&m, MIDI_TRS, tx(0x80, 72, 1), 0);
    midi_packet(&m, MIDI_TRS, tx(0x90, 61, 1), 0);
    assert(midi_highest(&m) == 72);
    midi_packet(&m, MIDI_TRS, tx(0xb0, 121, 0), 0);
    assert(!m.trs.ch[0].bend && midi_highest(&m) == 61);
    assert(!midi_channel(&m, 17) && midi_highest(&m) == 61);
    assert(midi_channel(&m, 16) && midi_highest(&m) == 60);
    assert(!midi_packet(&m, MIDI_TRS, tx(0x90, 99, 1), 0).status);
    midi_packet(&m, MIDI_TRS, tx(0x9f, 68, 1), 0);
    assert(midi_highest(&m) == 68);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0x9f, 80, 1), 0);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xbf, 64, 127), 0);
    assert(midi_clock_select(&m, MIDI_USB_DEVICE));
    assert(midi_usb_select(&m, MIDI_USB_HOST, 15));
    assert(!m.usb.ch[15].sustain && m.clock.lost && midi_highest(&m) == 68);
    assert(!midi_packet(&m, MIDI_USB_DEVICE, tx(0x9f, 88, 1), 0).status);
    assert(!midi_clock_select(&m, MIDI_USB_DEVICE));
    assert(!midi_packet(&m, MIDI_USB_HOST, tx(0x9f, 88, 1), 0).status);
    uint32_t p = midi_usb_encode((MidiEvent){MIDI_LOCAL,0x9f,88,1}, 15);
    assert(p == 0x01589ff9 && midi_packet(&m, MIDI_USB_HOST, p, 0).status == 0x9f);
    midi_disconnect(&m, MIDI_USB_DEVICE);
    assert(midi_highest(&m) == 88);
    midi_disconnect(&m, MIDI_USB_HOST);
    assert(midi_highest(&m) == 68);
    midi_disconnect(&m, MIDI_TRS);
    assert(midi_highest(&m) == 60);
    midi_panic(&m);
    assert(midi_highest(&m) == -1 && m.channel == 16 && m.cable == 15);
}

static void serial(void)
{
    Midi m;
    midi_init(&m);
    assert(midi_clock_select(&m, MIDI_TRS));
    const uint8_t bytes[] = {60,127,0x90,60,0xfa,127,72,0xf8,0xf9,0xfd,1,72,0};
    for (unsigned i = 0; i < sizeof bytes; ++i) {
        MidiEvent e = midi_trs_byte(&m, bytes[i], 7680 * i);
        assert(!midi_usb_encode(e, 0));
        if (i == 10) assert(midi_highest(&m) == 72);
    }
    assert(midi_highest(&m) == 60 && m.clock.position == 1);
    const uint8_t sx[] = {0xf0,90,1,0xf8,0xf7,99,1,0xf3,61,1,0x90,127,0xfc,0xf2,1,0xf8,2,4,5};
    for (unsigned i = 0; i < sizeof sx; ++i) midi_trs_byte(&m, sx[i], 500000 + i * 7680);
    assert(!m.clock.running && m.clock.position == 257 * 6 && midi_highest(&m) == 60);
    assert(!midi_trs_byte(&m, 0xc1, 700000).status);
    assert(midi_trs_byte(&m, 3, 701000).d1 == 3);
    assert(midi_channel(&m, 2));
    assert(midi_trs_byte(&m, 4, 702000).status == 0xc1);
    assert(midi_channel(&m, 0));
    midi_trs_byte(&m, 0x90, 703000);
    midi_trs_byte(&m, 77, 704000);
    midi_disconnect(&m, MIDI_TRS);
    assert(!midi_trs_byte(&m, 1, 705000).status && midi_highest(&m) == -1);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0x90, 40, 1), 0);
    uint32_t t = UINT32_MAX - 1000000u;
    midi_trs_byte(&m, 0xfe, t);
    midi_trs_byte(&m, 0x90, t + 100);
    midi_trs_byte(&m, 65, t + 200);
    midi_trs_byte(&m, 127, t + 300);
    midi_poll(&m, t + 7200299u);
    assert(midi_highest(&m) == 65);
    midi_poll(&m, t + 7200300u);
    assert(midi_highest(&m) == 40 && !m.trs.sensing);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xff, 0, 0), t + 7200400u);
    assert(midi_highest(&m) == -1);
}

static void bundled(void)
{
    Midi m;
    midi_init(&m);
    midi_clock_select(&m, MIDI_USB_DEVICE);
    midi_packet(&m, MIDI_USB_DEVICE, tx(0xfa, 0, 0), 0);
    for (unsigned i = 0; i < 80; ++i) {
        uint32_t t = (i / 2) * 1000000u;
        midi_packet(&m, MIDI_USB_DEVICE, tx(0xf8, 0, 0), t);
        assert(!m.clock.locked && m.clock.position == i + 1);
    }
    for (unsigned i = 1; i <= 24; ++i)
        midi_packet(&m, MIDI_USB_DEVICE, tx(0xf8, 0, 0), 39000000u + i * 500000u);
    assert(m.clock.locked && m.clock.period_t24 == 500000 && m.clock.position == 104);
}

static void master(void)
{
    Midi m;
    midi_init(&m);
    uint32_t start = UINT32_MAX - 24000u;
    assert(!midi_master_tempo(&m, 19) && !midi_master_tempo(&m, 301));
    assert(!midi_transport(&m, 0xf2, 16384, start));
    assert(!midi_transport(&m, 0xf8, 0, start));
    assert(midi_transport(&m, 0xf2, 2, start) && m.clock.position == 12);
    assert(midi_transport(&m, 0xfb, 0, start) && midi_poll(&m, start));
    assert(!midi_poll(&m, start) && m.clock.position == 13);
    assert(!midi_transport(&m, 0xf2, 0, start));
    assert(midi_transport(&m, 0xfc, 0, start) && !midi_poll(&m, start + 500000));
    unsigned worst = 0;
    const unsigned tempos[] = {20, 120, 137, 300};
    for (unsigned i = 0; i < sizeof tempos / sizeof *tempos; ++i) {
        unsigned bpm = tempos[i];
        assert(midi_master_tempo(&m, bpm));
        assert(midi_transport(&m, 0xfa, 0, start));
        unsigned count = 0;
        /* Ten minutes at 1 kHz, crossing multiple timer wraps. */
        for (unsigned ms = 0; ms < 600000; ++ms) {
            uint32_t now = start + ms * 24000u;
            if (midi_poll(&m, now)) {
                uint64_t expected = ((uint64_t)count * 60000000u + bpm - 1) / bpm;
                uint64_t error = (uint64_t)ms * 24000u - expected;
                assert(error < 24000 && m.clock.phase_t24 == start + (uint32_t)expected);
                if (error > worst) worst = (unsigned)error;
                ++count;
            }
        }
        assert(count == 240 * bpm && count == m.clock.position);
    }
    assert(!midi_poll(&m, start + 600100u * 24000u) && m.clock.lost && !m.clock.running);
    printf("Master: 4 x 10 min, max 1 kHz dispatch lag %u ticks, exact edge count and phase\n", worst);
}

static void follower(MidiPort port)
{
    Midi m;
    midi_init(&m);
    if (port == MIDI_USB_HOST) midi_usb_select(&m, port, 0);
    assert(midi_clock_select(&m, port));
    uint32_t start = UINT32_MAX - 900000u;
    midi_packet(&m, port, tx(0xfa, 0, 0), start - 24000);
    assert(!midi_transport(&m, 0xfa, 0, start));
    unsigned peak = 0;
    for (unsigned i = 0; i < 24000; ++i) {
        uint32_t ideal = start + i * 500000u;
        uint32_t now = ideal + (i % 2 ? 12000u : -12000u);
        midi_packet(&m, port == MIDI_TRS ? MIDI_USB_DEVICE : MIDI_TRS, tx(0xfc, 0, 0), now);
        midi_packet(&m, port, tx(0xf8, 0, 0), now);
        assert(!midi_poll(&m, now) && m.clock.position == i + 1);
        if (i >= 24) {
            assert(m.clock.locked && m.clock.period_t24 == 500000);
            uint32_t a = m.clock.phase_t24 - ideal, b = ideal - m.clock.phase_t24;
            unsigned error = a < b ? a : b;
            if (error > peak) peak = error;
            assert(error <= 2400);
        }
    }
    uint32_t last = start + 23999u * 500000u + 12000u;
    midi_packet(&m, port, tx(0xf2, 1, 0), last);
    assert(m.clock.position == 24000);
    midi_poll(&m, last + 5999999);
    assert(m.clock.running);
    midi_poll(&m, last + 6000000);
    assert(m.clock.lost && !m.clock.running && !m.clock.locked);
    for (unsigned i = 0; i <= 12; ++i)
        midi_packet(&m, port, tx(0xf8, 0, 0), last + 7000000 + i * 250000);
    assert(m.clock.locked && !m.clock.lost && !m.clock.running && m.clock.position == 24000);
    assert(m.clock.period_t24 == 250000);
    midi_packet(&m, port, tx(0xfb, 0, 0), last + 10010000);
    midi_packet(&m, port, tx(0xf8, 0, 0), last + 10250000);
    assert(m.clock.position == 24001);
    midi_packet(&m, port, tx(0xfc, 0, 0), last + 10251000);
    midi_packet(&m, port, tx(0xf2, 0, 1), last + 10252000);
    assert(!m.clock.running && m.clock.position == 768);
    midi_packet(&m, port, tx(0xfa, 0, 0), last + 10253000);
    assert(m.clock.running && m.clock.position == 0);
    midi_disconnect(&m, port);
    assert(m.clock.lost && !m.clock.running);
    assert(midi_clock_select(&m, MIDI_LOCAL) && !m.clock.lost && !m.clock.locked);
    printf("Follower %d: 24000 F8, peak settled phase error %u ticks (input +/-12000)\n", port, peak);
}

int main(void)
{
    codec(MIDI_USB_DEVICE);
    codec(MIDI_USB_HOST);
    ownership();
    serial();
    bundled();
    master();
    follower(MIDI_TRS);
    follower(MIDI_USB_DEVICE);
    follower(MIDI_USB_HOST);
    printf("MIDI passed; sizeof(Midi) = %zu\n", sizeof(Midi));
    return 0;
}
