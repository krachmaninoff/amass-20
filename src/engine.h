#ifndef AMASS20_ENGINE_H
#define AMASS20_ENGINE_H

#include "midi.h"
#include "voice.h"

enum { ENGINE_PACKETS = 64, ENGINE_FADE = 96 };

typedef struct {
    MidiPort port;
    uint32_t packet, t24;
} EnginePacket;

typedef struct {
    uint8_t wheel;
    bool pressed;
} EngineController;

/* Single audio owner. Keep in static/pool storage, not on the ISR stack.
 * Read voice for current telemetry, target for the latest accepted edit.
 * Use midi_* configuration/transport calls only on that same owner. */
typedef struct {
    Voice voice;
    Midi midi;
    Sound target;
    unsigned rack;
    uint32_t late, overflows, invalid_sounds, master_ticks;
    bool muted;

    Voice previous;
    unsigned fade, gain_left;
    float gain, gain_step, gain_target;
    bool pending, started;
    int note, bend;
    EngineController controls[2][16]; /* TRS and selected USB session */
    float wheel, midi_wheel;
    bool pressed, midi_pressed;
    EnginePacket packets[ENGINE_PACKETS];
    unsigned count;
    uint32_t step_q16, last_t24;
    bool rendered;
    /* Audio-owner only. Called for accepted channel events, never raw SysEx. */
    void (*performance)(MidiEvent);
    unsigned mg_ticks;
    float sync_hz;
    bool sync_started, low_first, free_on_loss, recovering;
} Engine;

void engine_init(Engine *e, float rate);
void engine_sound(Engine *e, const Sound *s); /* copied; invalid edits rejected whole */
void engine_rack(Engine *e,unsigned id);
void engine_key(Engine *e, unsigned index, int note); /* -1 releases physical index */
void engine_options(Engine *e,bool low_first,bool ignore_sustain,bool free_on_loss);
/* USB-MIDI 1.0 word (also normalized cable-zero TRS); wrapping 24 MHz ticks. */
void engine_packet(Engine *e, MidiPort port, uint32_t packet, uint32_t t24);
void engine_panic(Engine *e); /* flush all, silence until a new note-on */
/* Call BEFORE changing USB role/cable via midi_usb_select(&e->midi,...). */
void engine_disconnect(Engine *e, MidiPort port);
void engine_manual(Engine *e, float wheel_volts, bool pressed);
void engine_routing(Engine *e,unsigned channel,MidiPort source,unsigned bpm,unsigned mg_ticks);
/* 2*frames sign-extended Q23 words per buffer. NULL input = silence; may
 * render in place. master_q12 is 0..4096. first_t24 dates frame zero. */
void engine_render(Engine *e, int32_t *stereo_out, const int32_t *optional_stereo_in,
                   unsigned frames, uint32_t master_q12, uint32_t first_t24);

#endif
