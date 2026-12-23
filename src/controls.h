#ifndef AMASS20_CONTROLS_H
#define AMASS20_CONTROLS_H
#include "voice.h"

/* Version 1 record order. Append only. Knob assignments live separately. */
enum Parameter {
    WAVE1, RANGE1, WIDTH, MIX1, WAVE2, RANGE2, INTERVAL, MIX2,
    CENTS, GLIDE, PITCH_MG, PITCH_EG, HP_MG, HP_EG, LP_MG, LP_EG,
    DELAY, ATTACK1, RELEASE1, EXTEND, ATTACK2, DECAY, SUSTAIN, RELEASE2,
    MG_HZ, SHAPE, ESP_GAIN, THRESHOLD, LOW_CUT, HIGH_CUT, CV_ADJUST, MODEL,
    HP_FREQ, HP_PEAK, LP_FREQ, LP_PEAK, PARAMS
};
enum { PAGES=8 };
extern const char *const pages[PAGES];
float control_get(const Sound *s,int id);
bool control_set(Sound *s,int id,float value);
bool control_cc(Sound *s,int id,unsigned value);
float cutoff_position(float hz);
float control_position(int model,int id,float value);
bool control_travel(Sound *s,int id,float position);
bool control_turn(Sound *s,int id,int delta,bool fine,bool travel);
void control_edit(Sound *s,int id,int delta,bool fine);
void control_readout(const Sound *s,int id,PanelKnob *knob);
#endif
