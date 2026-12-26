#ifndef AMASS20_MIDI_H
#define AMASS20_MIDI_H

#include <stdbool.h>
#include <stdint.h>

/* Single owner, no I/O. All t24 values are wrapping 24 MHz timestamps.
 * Initialize once; treat fields as read-only outside midi.c. */
typedef enum { MIDI_LOCAL, MIDI_TRS, MIDI_USB_DEVICE, MIDI_USB_HOST } MidiPort;
enum { MIDI_KEYS = 27, MIDI_PPQN = 24, MIDI_WINDOW = 12 };

typedef struct {
    MidiPort port;
    uint8_t status, d1, d2; /* wire bytes; status 0 = incomplete, rejected or filtered */
} MidiEvent;

typedef struct {
    uint32_t down[4], sounding[4];
    int16_t bend; /* -8192 .. 8191; no automatic pitch or wheel mapping */
    bool sustain;
} MidiChannel;

typedef struct {
    MidiChannel ch[16];
    uint32_t last_rx;
    bool sensing;
} MidiInput;

typedef struct {
    MidiPort source; /* MIDI_LOCAL = internal master */
    uint32_t position; /* index of NEXT playing F8, 24 per quarter note */
    uint32_t period_t24, phase_t24; /* estimated interval and last edge */
    bool running, locked, lost;
    unsigned bpm; /* internal setting, independent of external estimate */
    uint32_t history[MIDI_WINDOW], watchdog, accumulator;
    unsigned used, write, steady;
    bool pending;
} MidiClock;

typedef struct {
    MidiClock clock;
    MidiInput trs, usb;
    MidiPort usb_role;
    uint8_t cable, channel, keys[MIDI_KEYS];
    uint8_t status, first;
    bool partial, ignore_sustain;
} Midi;

void midi_init(Midi *m); /* omni, USB device cable 0, internal 120 BPM stopped */
bool midi_channel(Midi *m, unsigned channel); /* 0 omni, 1..16; change releases external keys */
bool midi_usb_select(Midi *m, MidiPort role, unsigned cable); /* change ends USB session */
bool midi_key(Midi *m, unsigned key, int note); /* physical key 0..26, -1 releases by key */
int midi_highest(const Midi *m); /* 0..127 or -1 for gate off */
int midi_lowest(const Midi *m);
void midi_pedal(Midi *m,bool ignore);
void midi_disconnect(Midi *m, MidiPort port); /* scoped link loss / queue overflow */
void midi_panic(Midi *m); /* clear owners, parsers and transport, keep configuration */

/* USB-MIDI 1.0 word: cable/CIN in low byte. Also accepts normalized TRS
 * packets on cable 0. Use only one TRS path. RX never transmits. */
MidiEvent midi_packet(Midi *m, MidiPort port, uint32_t packet, uint32_t t24);
MidiEvent midi_trs_byte(Midi *m, uint8_t byte, uint32_t t24);
uint32_t midi_usb_encode(MidiEvent local, unsigned cable); /* 0 on invalid or non-local */

bool midi_clock_select(Midi *m, MidiPort source); /* source change stops and rewinds */
bool midi_master_tempo(Midi *m, unsigned bpm); /* 20..300 */
bool midi_transport(Midi *m, uint8_t status, unsigned spp, uint32_t t24); /* local FA/FB/FC/F2 */
/* Service after timestamp-ordered RX, at least every 1 ms. True exactly on
 * a generated master tick (eligible for explicit F8 output), never on RX. */
bool midi_poll(Midi *m, uint32_t t24);

#endif
