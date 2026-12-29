#ifndef AMASS20_VOICE_H
#define AMASS20_VOICE_H
#include "patch.h"
#include "filter.h"
#include "esp.h"
#include "panel.h"
#include "rack.h"

typedef struct {
    Patch cables;
    PanelFilter filters;
    int wave1, range1, wave2, range2; /* detents 0..3, long feet first */
    float width, cents, interval, glide, mix1, mix2;
    float pitch_mg, pitch_eg, hp_mg, hp_eg, lp_mg, lp_eg;
    float delay, attack1, release1, hold, attack2, decay, sustain, release2;
    float mg_hz, shape, gain, low_cut, high_cut, threshold, cv_adjust;
} Sound;

typedef struct { bool gate; unsigned wait; float value; int stage; float decay_carry; } Envelope;
typedef struct {
    uint32_t seed;
    float phase,from[2],to[2],character,drive,drift,width;
} AnalogState;
typedef struct {
    Sound sound;
    AmEsp esp;
    AmFilter hp,lp;
    Envelope a,b;
    float rate, volts[JACK_COUNT], input[KEY_CV], offset[KEY_CV];
    unsigned fade[KEY_CV];
    float key_hz, target_hz, freq1, freq2, last, dc;
    uint32_t phase1,phase2,mg; /* wrapping Q0.32 cycles */
    uint32_t seed;
    int32_t pink[12],pink_sum; /* signed Q23; sum of twelve fits int32 */
    unsigned count;
    bool clock, gate;
    float glide_carry;
    Analog analog;
    AnalogState color;
    bool stable_pitch;
    float tracked_hz;
    RackState rack;
} Voice;
static inline PanelMotion voice_motion(const Voice *v)
{
    return (PanelMotion){{v->phase1,v->phase2,v->mg},{v->a.value,v->b.value},
                         {(uint8_t)v->a.stage,(uint8_t)v->b.stage},v->gate};
}
static inline void voice_signals(const Voice *v,PanelSignals *s)
{
    s->rack=v->rack.id;
    for (int j=1;j<JACK_COUNT;++j) s->volts[j]=inlet(j)?v->input[j]:v->volts[j];
    s->hz=v->tracked_hz;
    s->confidence=v->esp.confidence;
    s->threshold=v->sound.threshold<.001f?.001f:v->sound.threshold;
    s->peak=v->esp.peak;
    s->gate=v->esp.gate;
    s->stable=v->stable_pitch;
}
Sound initial_sound(void);
void voice_init(Voice *v, float rate, uint32_t seed);
void voice_rack(Voice *v,unsigned id);
/* Single owner: call between render blocks with UI-validated parameter ranges. */
bool voice_patch(Voice *v, Patch cables);
void voice_note(Voice *v, int note);
float voice_sample(Voice *v, float wheel_volts, bool pressed, float external);
float saw(float phase, float step);
/* Oscillator measurements use the actual mixer taps. Phases [0,1), steps
   [0,.45], duty (0,.5]. */
float ring_tap(float p,float q,float dp,float dq,float duty);
#endif
