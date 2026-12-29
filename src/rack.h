#ifndef AMASS20_RACK_H
#define AMASS20_RACK_H

#include "patch.h"

/* Session instrument, independent of the AM20 program and the preset index.
   Alternate racks share a three-socket expansion position on the matrix. */
enum RackId {
    RACK_CLASSIC, RACK_FOLD, RACK_PHASE, RACK_SYNC, RACK_SUB, RACK_CHOIR,
    RACK_BELL, RACK_PLUCK, RACK_REED, RACK_VOWEL, RACK_GONG,
    RACK_LOGIC, RACK_CLOCK, RACK_STEPS, RACK_GATE, RACK_SWARM, RACK_COUNT
};
typedef struct {
    const char *name, *circuit, *tip;
    const char *signal, *control, *output;
    unsigned normal_signal, normal_control;
    uint32_t color;
    const char *shape; /* sixteen samples, 0..9, for the engraved module icon */
} RackSpec;
typedef struct {
    unsigned id;
    float phase, phase_b, last, memory;
    int16_t delay[512]; /* Q2.14, two virtual units of headroom */
    unsigned head;
    bool edge;
} RackState;
extern const RackSpec racks[RACK_COUNT];
enum RackPath { HP_TO_LP, LP_TO_HP, PARALLEL_BANDS };
static inline enum RackPath rack_path(unsigned id)
{
    switch (id) {
    case RACK_CHOIR: case RACK_VOWEL: case RACK_SWARM: return PARALLEL_BANDS;
    case RACK_PLUCK: case RACK_REED: case RACK_BELL: case RACK_GONG: return LP_TO_HP;
    default: return HP_TO_LP;
    }
}
const char *rack_tag(unsigned id,int j);
const char *rack_normal(unsigned id,int j);

/* The block owner supplies oscillator phases and normalized patch inputs. */
typedef struct {
    float p,step,one,signal,control,width,rate;
} RackFrame;
float rack_sample(RackState *state,const RackFrame *frame);
#endif
