#include "midi.h"

#include <string.h>

/* Ticks per F8 = (24 MHz * 60 / 24) / BPM. */
#define PULSE_UNIT 60000000u
#define SENSE_TIMEOUT 7200000u
#define CLOCK_TIMEOUT 6000000u

static MidiInput *input(Midi *m, MidiPort port)
{
    if (port == MIDI_TRS) return &m->trs;
    if (port == m->usb_role) return &m->usb;
    return NULL;
}

static void reset_clock(MidiClock *c, MidiPort source)
{
    unsigned bpm = c->bpm;
    *c = (MidiClock){ .source = source, .bpm = bpm };
    if (source == MIDI_LOCAL) c->period_t24 = PULSE_UNIT / bpm;
}

void midi_init(Midi *m)
{
    memset(m, 0, sizeof *m);
    m->usb_role = MIDI_USB_DEVICE;
    m->clock.bpm = 120;
    reset_clock(&m->clock, MIDI_LOCAL);
}

void midi_panic(Midi *m)
{
    memset(m->keys, 0, sizeof m->keys);
    memset(&m->trs, 0, sizeof m->trs);
    memset(&m->usb, 0, sizeof m->usb);
    m->status = 0;
    m->partial = false;
    reset_clock(&m->clock, m->clock.source);
}

bool midi_channel(Midi *m, unsigned channel)
{
    if (channel > 16) return false;
    if (channel != m->channel) {
        memset(m->trs.ch, 0, sizeof m->trs.ch);
        memset(m->usb.ch, 0, sizeof m->usb.ch);
        /* Filter complete messages. A serial sender may run indefinitely
         * without repeating the status byte, even across a UI edit. */
        m->channel = (uint8_t)channel;
    }
    return true;
}

static void clock_lost(MidiClock *c)
{
    uint32_t position = c->position;
    reset_clock(c, c->source);
    c->position = position;
    c->lost = true;
}

void midi_disconnect(Midi *m, MidiPort port)
{
    MidiInput *in = input(m, port);
    if (port == MIDI_LOCAL) memset(m->keys, 0, sizeof m->keys);
    if (!in) return;
    memset(in, 0, sizeof *in);
    if (port == MIDI_TRS) {
        m->status = 0;
        m->partial = false;
    }
    if (port == m->clock.source) clock_lost(&m->clock);
}

bool midi_usb_select(Midi *m, MidiPort role, unsigned cable)
{
    if ((role != MIDI_USB_DEVICE && role != MIDI_USB_HOST) || cable > 15) return false;
    if (role != m->usb_role || cable != m->cable) {
        midi_disconnect(m, m->usb_role);
        m->usb_role = role;
        m->cable = (uint8_t)cable;
    }
    return true;
}

bool midi_key(Midi *m, unsigned key, int note)
{
    if (key >= MIDI_KEYS || note < -1 || note > 127) return false;
    m->keys[key] = (uint8_t)(note + 1);
    return true;
}

int midi_highest(const Midi *m)
{
    int top = -1;
    for (unsigned i = 0; i < MIDI_KEYS; ++i) {
        int note = (int)m->keys[i] - 1;
        if (note > top) top = note;
    }
    for (int w = 3; w >= 0 && top < w * 32 + 31; --w) {
        uint32_t notes = 0;
        for (unsigned i = 0; i < 16; ++i)
            notes |= m->trs.ch[i].sounding[w] | m->usb.ch[i].sounding[w];
        if (notes) {
            int note = w * 32;
            while ((notes >>= 1) != 0) ++note;
            return top > note ? top : note;
        }
    }
    return top;
}

int midi_lowest(const Midi *m)
{
    int bottom=128;
    for (unsigned i=0;i<MIDI_KEYS;++i)
        if (m->keys[i] && m->keys[i]-1<bottom) bottom=m->keys[i]-1;
    for (int w=0;w<4 && w*32<bottom;++w) {
        uint32_t notes=0;
        for (int i=0;i<16;++i) notes|=m->trs.ch[i].sounding[w]|m->usb.ch[i].sounding[w];
        if (notes) {
            int n=w*32;
            while (!(notes&1)) { ++n; notes>>=1; }
            if (n<bottom) bottom=n;
        }
    }
    return bottom==128?-1:bottom;
}

static void controller(MidiChannel *ch, uint8_t cc, uint8_t value)
{
    if (cc == 120) { /* All Sound Off bypasses the damper. */
        memset(ch->down, 0, sizeof ch->down);
        memset(ch->sounding, 0, sizeof ch->sounding);
    } else if (cc == 64 || cc == 121) {
        if (cc == 121) ch->bend = 0;
        ch->sustain = cc == 64 && value >= 64;
    } else if (cc >= 123) { /* All Notes Off, also implicit in channel mode changes */
        memset(ch->down, 0, sizeof ch->down);
    } else {
        return;
    }
    if (!ch->sustain) memcpy(ch->sounding, ch->down, sizeof ch->down);
}

void midi_pedal(Midi *m,bool ignore)
{
    m->ignore_sustain=ignore;
    if (ignore) for (int i=0;i<16;++i) {
        controller(&m->usb.ch[i],64,0);
        controller(&m->trs.ch[i],64,0);
    }
}

static void channel_event(MidiChannel *ch, MidiEvent e)
{
    unsigned kind = e.status >> 4;
    if (kind == 8 || kind == 9) {
        unsigned word = e.d1 / 32;
        uint32_t bit = UINT32_C(1) << (e.d1 % 32);
        if (kind == 9 && e.d2) {
            ch->down[word] |= bit;
            ch->sounding[word] |= bit;
        } else {
            ch->down[word] &= ~bit;
            if (!ch->sustain) ch->sounding[word] &= ~bit;
        }
    } else if (kind == 11) {
        controller(ch, e.d1, e.d2);
    } else if (kind == 14) {
        ch->bend = (int16_t)(e.d1 + 128 * e.d2 - 8192);
    }
}

bool midi_clock_select(Midi *m, MidiPort source)
{
    if (source != MIDI_LOCAL && !input(m, source)) return false;
    if (m->clock.source != source) reset_clock(&m->clock, source);
    return true;
}

bool midi_master_tempo(Midi *m, unsigned bpm)
{
    if (bpm < 20 || bpm > 300) return false;
    m->clock.bpm = bpm;
    if (m->clock.source == MIDI_LOCAL) m->clock.period_t24 = PULSE_UNIT / bpm;
    return true;
}

static bool transport(MidiClock *c, uint8_t status, unsigned spp, uint32_t now)
{
    switch (status) {
    case 0xf2:
        if (c->running || spp > 16383) return false;
        c->position = spp * (MIDI_PPQN / 4u);
        break;
    case 0xfa:
    case 0xfb:
        if (status == 0xfa) c->position = 0;
        c->running = true;
        c->pending = c->source == MIDI_LOCAL;
        c->accumulator = 0;
        c->watchdog = now;
        break;
    case 0xfc:
        c->running = c->pending = false;
        break;
    default:
        return false;
    }
    return true;
}

bool midi_transport(Midi *m, uint8_t status, unsigned spp, uint32_t now)
{
    return m->clock.source == MIDI_LOCAL && transport(&m->clock, status, spp, now);
}

/* Ignore an older timestamp instead of treating small producer skew as a wrap. */
static bool expired(uint32_t now, uint32_t since, uint32_t limit)
{
    uint32_t age = now - since;
    return age < UINT32_C(0x80000000) && age >= limit;
}

static void check_clock(MidiClock *c, uint32_t now)
{
    uint32_t limit = 3u * c->period_t24;
    if (limit < CLOCK_TIMEOUT) limit = CLOCK_TIMEOUT;
    if ((c->used || c->running) && expired(now, c->watchdog, limit)) clock_lost(c);
}

static void follow(MidiClock *c, uint32_t now)
{
    /* Count actual messages, including bundled USB clocks. Estimate tempo
     * over up to half a quarter; steer phase 1/4 of the prediction error. */
    if (c->running) ++c->position;
    c->watchdog = now;
    c->lost = false;
    if (c->used) {
        unsigned oldest = c->used == MIDI_WINDOW ? c->write : 0;
        uint32_t period = (now - c->history[oldest]) / c->used;
        if (period >= PULSE_UNIT / 320u && period <= PULSE_UNIT / 19u) {
            unsigned previous = c->write ? c->write - 1 : MIDI_WINDOW - 1;
            uint32_t interval = now - c->history[previous];
            /* A plausible mean alone cannot establish lock: two pulses
             * per USB transfer can have a perfect long-term average. */
            if (interval < period - period / 4 || interval > period + period / 4)
                c->steady = 0;
            else if (c->steady < MIDI_WINDOW)
                ++c->steady;
            c->period_t24 = period;
            c->locked = c->steady == MIDI_WINDOW;
            uint32_t elapsed = now - c->phase_t24;
            if (elapsed < period / 2 || elapsed > period + period / 2) {
                c->phase_t24 = now;
            } else {
                c->phase_t24 += (3 * period + elapsed + 2) / 4;
            }
        } else {
            c->used = c->write = c->steady = c->period_t24 = 0;
            c->locked = false;
        }
    }
    if (!c->used) c->phase_t24 = now;
    c->history[c->write] = now;
    if (++c->write == MIDI_WINDOW) c->write=0;
    if (c->used < MIDI_WINDOW) ++c->used;
}

static void check_sensing(Midi *m, MidiPort port, uint32_t now)
{
    MidiInput *in = input(m, port);
    if (in && in->sensing && expired(now, in->last_rx, SENSE_TIMEOUT))
        midi_disconnect(m, port);
}

bool midi_poll(Midi *m, uint32_t now)
{
    MidiClock *c = &m->clock;
    check_sensing(m, MIDI_TRS, now);
    check_sensing(m, m->usb_role, now);
    if (c->source != MIDI_LOCAL) {
        check_clock(c, now);
        return false;
    }
    if (!c->running) return false;

    /* Keep fractional cycles, not rounded periods. Never send a catch-up
     * burst if service missed an entire interval. */
    uint32_t delta = now - c->watchdog;
    if (delta >= UINT32_C(0x80000000)) return false;
    if (delta > c->period_t24 + 1u) {
        clock_lost(c);
        return false;
    }
    c->watchdog = now;
    c->accumulator += delta * c->bpm;
    if (c->accumulator >= (c->pending ? PULSE_UNIT : 2u * PULSE_UNIT)) {
        clock_lost(c);
        return false;
    }
    if (c->pending) {
        c->pending = false;
    } else if (c->accumulator >= PULSE_UNIT) {
        c->accumulator -= PULSE_UNIT;
    } else {
        return false;
    }
    c->phase_t24 = now - c->accumulator / c->bpm;
    c->lost = false;
    ++c->position;
    return true;
}

/* Return the canonical USB code index, or zero. No SysEx, editor or
 * firmware commands cross this boundary. Unused payload must be zero. */
static unsigned code_index(MidiEvent e)
{
    if (e.d1 > 127 || e.d2 > 127 || e.status < 0x80) return 0;
    if (e.status < 0xf0) {
        if ((e.status & 0xe0) == 0xc0 && e.d2) return 0;
        return e.status >> 4;
    }
    if (e.status == 0xf2) return 3;
    if (e.d1 || e.d2) return 0;
    switch (e.status) {
    case 0xf8: case 0xfa: case 0xfb: case 0xfc: case 0xfe: case 0xff: return 15;
    default: return 0;
    }
}

uint32_t midi_usb_encode(MidiEvent e, unsigned cable)
{
    unsigned cin = code_index(e);
    if (!cin || e.port != MIDI_LOCAL || cable > 15) return 0;
    return cin | (cable << 4) | ((uint32_t)e.status << 8) |
           ((uint32_t)e.d1 << 16) | ((uint32_t)e.d2 << 24);
}

static MidiEvent receive(Midi *m, MidiInput *in, MidiEvent e, uint32_t now)
{
    if (e.status < 0xf0) {
        unsigned channel = e.status & 15;
        if (m->channel && channel + 1 != m->channel) return (MidiEvent){0};
        if (m->ignore_sustain && (e.status>>4)==11 && e.d1==64) return (MidiEvent){0};
        channel_event(&in->ch[channel], e);
    } else if (e.status == 0xfe) {
        in->sensing = true;
    } else if (e.status == 0xff) {
        midi_disconnect(m, e.port);
    } else if (e.port == m->clock.source) {
        check_clock(&m->clock, now);
        if (e.status == 0xf8) follow(&m->clock, now);
        else transport(&m->clock, e.status, e.d1 + 128u * e.d2, now);
    }
    return e;
}

MidiEvent midi_packet(Midi *m, MidiPort port, uint32_t packet, uint32_t now)
{
    MidiInput *in = input(m, port);
    MidiEvent e = {port, (uint8_t)(packet >> 8), (uint8_t)(packet >> 16), (uint8_t)(packet >> 24)};
    unsigned cable = port == MIDI_TRS ? 0 : m->cable;
    unsigned cin = packet & 15;
    if (!in || !cin || cin != code_index(e) || ((packet >> 4) & 15) != cable)
        return (MidiEvent){0};
    check_sensing(m, port, now);
    in->last_rx = now;
    return receive(m, in, e, now);
}

MidiEvent midi_trs_byte(Midi *m, uint8_t byte, uint32_t now)
{
    check_sensing(m, MIDI_TRS, now);
    m->trs.last_rx = now;
    if (byte >= 0xf8) {
        MidiEvent e = {MIDI_TRS, byte, 0, 0};
        if (code_index(e)) return receive(m, &m->trs, e, now);
    } else if (byte & 0x80) {
        /* Any system common status cancels running status. Ignore SysEx
         * data without buffering; the next non-realtime status resyncs. */
        m->partial = false;
        m->status = byte < 0xf0 || byte == 0xf2 ? byte : 0;
    } else if (m->status) {
        if (!m->partial && (m->status & 0xe0) != 0xc0) {
            m->first = byte;
            m->partial = true;
        } else {
            MidiEvent e = {MIDI_TRS, m->status, m->partial ? m->first : byte, m->partial ? byte : 0};
            m->partial = false;
            if (m->status == 0xf2) m->status = 0;
            return receive(m, &m->trs, e, now);
        }
    }
    return (MidiEvent){0};
}
