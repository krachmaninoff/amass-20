#include "engine.h"
#include "controls.h"

#include <math.h>
#include <string.h>

/* All compared times must be within one half-range of one another. */
static bool before(uint32_t a, uint32_t b)
{
    return a - b >= UINT32_C(0x80000000);
}

void engine_init(Engine *e, float rate)
{
    memset(e, 0, sizeof *e);
    if (!(rate >= 16000 && rate <= 192000)) rate = 24000000.f / 544;
    voice_init(&e->voice, rate, 1978);
    midi_init(&e->midi);
    e->note = -1;
    e->target = e->voice.sound;
    /* Preserve the exact FM-1 clock ratio even with a rounded rate. */
    e->step_q16 = fabsf(rate - 24000000.f / 544) < .5f ? 544u << 16 :
                  (uint32_t)(24000000.f * 65536.f / rate + .5f);
}

void engine_sound(Engine *e, const Sound *s)
{
    if (s && patch_valid(&s->cables)) {
        Sound next = *s;
        int i = 0;
        for (; i < PARAMS; ++i)
            if (!control_set(&next, i, control_get(s, i))) break;
        if (i == PARAMS) {
            e->target = next;
            e->pending = true;
            return;
        }
    }
    ++e->invalid_sounds;
}

void engine_rack(Engine *e,unsigned id)
{
    if (id>=RACK_COUNT || id==e->rack) return;
    e->rack=id;
    e->pending=true;
}

/* Blend complete outputs instead of changing the meaning of cable values
 * mid-graph. Finish each transition before adopting the latest pending edit. */
static void adopt(Engine *e)
{
    Sound *s = &e->voice.sound;
    e->pending = false;
    if (e->started && !e->muted) {
        bool changed = e->voice.rack.id!=e->rack || memcmp(&s->cables, &e->target.cables, sizeof(Patch)) != 0;
        for (int i = 0; i < PARAMS && !changed; ++i)
            changed = control_get(s, i) != control_get(&e->target, i);
        if (changed) {
            e->previous = e->voice;
            e->fade = ENGINE_FADE;
        }
    }
    *s = e->target;
    voice_rack(&e->voice,e->rack);
}

static void silence(Engine *e)
{
    if (!e->muted) {
        Analog analog=e->voice.analog;
        bool stable=e->voice.stable_pitch;
        voice_init(&e->voice, e->voice.rate, 1978);
        voice_rack(&e->voice,e->rack);
        e->voice.stable_pitch=stable;
        e->voice.analog=analog;
        e->voice.sound = e->target;
    }
    e->muted = true;
    e->started = false;
    e->note = -1;
    e->bend = 0;
    e->fade = e->gain_left = 0;
    e->gain = e->gain_target = 0;
}

void engine_manual(Engine *e, float wheel_volts, bool pressed)
{
    e->wheel = isfinite(wheel_volts) ? fminf(5, fmaxf(-5, wheel_volts)) : 0;
    e->pressed = pressed;
}

void engine_panic(Engine *e)
{
    midi_panic(&e->midi);
    e->count = 0;
    memset(e->controls, 0, sizeof e->controls);
    e->midi_wheel = 0;
    e->midi_pressed = false;
    e->sync_started = false;
    e->recovering = false;
    engine_manual(e, 0, false);
    silence(e);
}

/* Equal pitches: prefer a local key, then TRS, then USB; low channel
 * number wins within a port. A sustained note still owns its bend. */
static int bend_for(const Midi *m, int note)
{
    for (unsigned i = 0; i < MIDI_KEYS; ++i)
        if (m->keys[i] == note + 1) return 0;
    uint32_t bit = UINT32_C(1) << (note % 32);
    const MidiInput *ports[] = {&m->trs, &m->usb};
    for (unsigned p = 0; p < 2; ++p) {
        for (unsigned i = 0; i < 16; ++i) {
            const MidiChannel *ch = &ports[p]->ch[i];
            if (ch->sounding[note / 32] & bit) return ch->bend;
        }
    }
    return 0;
}

static void reconcile(Engine *e, bool hard_off)
{
    int note = e->low_first?midi_lowest(&e->midi):midi_highest(&e->midi);
    if (note < 0 && hard_off) {
        silence(e);
        return;
    }
    int bend = note < 0 ? 0 : bend_for(&e->midi, note);
    if (note == e->note && bend == e->bend) return;
    e->note = note;
    e->bend = bend;
    if (note >= 0) e->muted = false;
    Voice *v = &e->voice;
    voice_note(v, note);
    if (bend) v->target_hz *= exp2f(bend / (8192.f * 6));
    if (e->fade) {
        e->previous.gate = v->gate;
        e->previous.target_hz = v->target_hz;
    }
}

void engine_options(Engine *e,bool low_first,bool ignore_sustain,bool free_on_loss)
{
    e->free_on_loss=free_on_loss;
    if (e->low_first==low_first && e->midi.ignore_sustain==ignore_sustain) return;
    e->low_first=low_first;
    midi_pedal(&e->midi,ignore_sustain);
    reconcile(e,false);
}

void engine_key(Engine *e, unsigned index, int note)
{
    if (midi_key(&e->midi, index, note)) reconcile(e, false);
}

static void controllers(Engine *e)
{
    unsigned wheel = 0;
    bool pressed = false;
    for (unsigned p = 0; p < 2; ++p) {
        for (unsigned i = 0; i < 16; ++i) {
            EngineController c = e->controls[p][i];
            if (c.wheel > wheel) wheel = c.wheel;
            pressed |= c.pressed;
        }
    }
    e->midi_wheel = wheel * (5.f / 127);
    e->midi_pressed = pressed;
}

static void lost(Engine *e, MidiPort port)
{
    if (port == MIDI_LOCAL) engine_manual(e, 0, false);
    else {
        memset(e->controls[port != MIDI_TRS], 0, sizeof e->controls[0]);
        controllers(e);
    }
    reconcile(e, true);
}

void engine_disconnect(Engine *e, MidiPort port)
{
    if (port != MIDI_LOCAL && port != MIDI_TRS && port != e->midi.usb_role) return;
    unsigned keep = 0;
    for (unsigned i = 0; i < e->count; ++i)
        if (e->packets[i].port != port) e->packets[keep++] = e->packets[i];
    e->count = keep;
    midi_disconnect(&e->midi, port);
    lost(e, port);
}

void engine_packet(Engine *e, MidiPort port, uint32_t packet, uint32_t t24)
{
    if (port != MIDI_TRS && port != e->midi.usb_role) return;
    if (((packet >> 4) & 15) != (port == MIDI_TRS ? 0u : e->midi.cable)) return;
    if (e->count == ENGINE_PACKETS) {
        ++e->overflows;
        engine_disconnect(e, port); /* a dropped release must not strand a note */
        return;
    }
    unsigned i = e->count++;
    while (i && before(t24, e->packets[i-1].t24)) {
        e->packets[i] = e->packets[i-1];
        --i;
    }
    e->packets[i] = (EnginePacket){port, packet, t24};
}

void engine_routing(Engine *e,unsigned channel,MidiPort source,unsigned bpm,unsigned mg_ticks)
{
    if (channel>16 || bpm<20 || bpm>300 ||
        (source!=MIDI_LOCAL && source!=MIDI_TRS && source!=e->midi.usb_role) ||
        (mg_ticks && mg_ticks!=6 && mg_ticks!=12 && mg_ticks!=24 && mg_ticks!=48 && mg_ticks!=96)) return;
    if (channel!=e->midi.channel) {
        midi_channel(&e->midi,channel);
        memset(e->controls,0,sizeof e->controls);
        controllers(e);
        reconcile(e,false);
    }
    if (source!=e->midi.clock.source || mg_ticks!=e->mg_ticks) e->sync_started=e->recovering=false;
    midi_clock_select(&e->midi,source);
    midi_master_tempo(&e->midi,bpm);
    e->mg_ticks=mg_ticks;
}

static void sync_edge(Engine *e)
{
    MidiClock *c=&e->midi.clock;
    if (!e->mg_ticks || !c->running) return;
    unsigned offset=(c->position-1u)%e->mg_ticks;
    uint32_t phase=(uint32_t)(offset*(4294967296.f/e->mg_ticks));
    e->voice.mg=phase;
    if (e->fade) e->previous.mg=phase;
    e->sync_started=true;
    e->sync_hz=c->period_t24 ? 24000000.f/c->period_t24/e->mg_ticks : 0;
}

static void poll_midi(Engine *e, uint32_t now)
{
    Midi *m = &e->midi;
    bool trs = m->trs.sensing, usb = m->usb.sensing;
    if (midi_poll(m, now)) { ++e->master_ticks; sync_edge(e); }
    if (m->clock.lost && e->sync_started) e->recovering=true;
    if (trs && !m->trs.sensing) lost(e, MIDI_TRS);
    if (usb && !m->usb.sensing) lost(e, m->usb_role);
}

static void receive(Engine *e, EnginePacket p)
{
    /* midi_packet can expire active sensing internally, even on another
     * FE. Observe the expiry before that packet can re-arm the link. */
    if (e->midi.trs.sensing || e->midi.usb.sensing) poll_midi(e, p.t24);
    MidiEvent ev = midi_packet(&e->midi, p.port, p.packet, p.t24);
    if (!ev.status) return;
    if (ev.status<0xf0 && e->performance) e->performance(ev);
    if (ev.port==e->midi.clock.source) {
        if (ev.status==0xf8) sync_edge(e);
        else if (ev.status==0xfa || ev.status==0xfb || ev.status==0xfc) e->sync_started=e->recovering=false;
    }
    if (ev.status == 0xff) lost(e, p.port);
    unsigned kind = ev.status >> 4;
    if (kind == 11) {
        EngineController *c = &e->controls[p.port != MIDI_TRS][ev.status & 15];
        switch (ev.d1) {
        case 1: c->wheel = ev.d2; controllers(e); break;
        case 80: c->pressed = ev.d2 >= 64; controllers(e); break;
        case 120: case 121: *c = (EngineController){0}; controllers(e); break;
        case 71: control_cc(&e->target,LP_PEAK,ev.d2); e->pending=true; break;
        case 74: control_cc(&e->target,LP_FREQ,ev.d2); e->pending=true; break;
        }
    }
    if (kind == 8 || kind == 9 || kind == 14 || kind == 11)
        reconcile(e, kind == 11 && ev.d1 == 120);
}

static float render_voice(Engine *e,Voice *v,float wheel,bool pressed,float input)
{
    if (!e->mg_ticks) return voice_sample(v,wheel,pressed,input);
    float free_hz=v->sound.mg_hz;
    v->sound.mg_hz=e->sync_started && (e->midi.clock.running || (e->recovering && e->free_on_loss)) ? e->sync_hz : 0;
    float x=voice_sample(v,wheel,pressed,input);
    v->sound.mg_hz=free_hz;
    return x;
}

static float sample(Engine *e, float input, float master)
{
    if (e->pending && !e->fade) adopt(e);
    if (e->muted) return 0;
    if (master != e->gain_target) {
        e->gain_target = master;
        e->gain_left = master ? ENGINE_FADE : 0;
        e->gain_step = (master - e->gain) / ENGINE_FADE;
        if (!master) e->gain = 0;
    }
    if (e->gain_left) e->gain = --e->gain_left ? e->gain + e->gain_step : master;
    float wheel = e->wheel + e->midi_wheel;
    bool pressed = e->pressed || e->midi_pressed;
    float x = render_voice(e,&e->voice, wheel, pressed, input);
    if (e->fade) {
        float old = render_voice(e,&e->previous, wheel, pressed, input);
        float weight = e->fade-- * (1.f / ENGINE_FADE);
        x = old * weight + x * (1 - weight);
    }
    e->started = true;
    return x * e->gain;
}

void engine_render(Engine *e, int32_t *out, const int32_t *in, unsigned frames,
                   uint32_t master_q12, uint32_t first_t24)
{
    float master = master_q12 >= 4096 ? 1.f : master_q12 * (1.f / 4096);
    uint32_t now = first_t24, frac = 0;
    unsigned used = 0;
    for (unsigned i = 0; i < frames; ++i) {
        while (used < e->count && !before(now, e->packets[used].t24)) {
            EnginePacket p = e->packets[used++];
            /* A time between the last frame and this one legitimately
             * rounds up to frame zero, even across a block boundary. */
            if (before(p.t24, first_t24) &&
                (!e->rendered || !before(e->last_t24, p.t24))) ++e->late;
            receive(e, p);
        }
        if (!(i % 16)) poll_midi(e, now);
        float input = 0;
        if (in) {
            input = ((float)in[0] + (float)in[1]) * (1.f / 16777216);
            in += 2;
        }
        float x = sample(e, input, master);
        int32_t q = !isfinite(x) ? 0 : x >= 1 ? 8388607 : x <= -1 ? -8388608 :
                    (int32_t)(x * 8388608.f);
        *out++ = q;
        *out++ = q;
        e->last_t24 = now;
        e->rendered = true;
        frac += e->step_q16;
        now += frac >> 16;
        frac &= 65535;
    }
    e->count -= used;
    if (used && e->count) memmove(e->packets, e->packets + used, e->count * sizeof *e->packets);
}
