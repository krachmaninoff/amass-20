#ifndef AMASS20_PANEL_H
#define AMASS20_PANEL_H

#include <stdbool.h>
#include <stdint.h>
#include "patch.h"

enum { PANEL_SIZE = 240 };
enum { STARTUP_SEAT_MS=640, STARTUP_MS=920, STARTUP_FRAME_MS=16,
       STARTUP_TOTAL_MS=STARTUP_MS+1000 };
void startup_draw(uint16_t *pixels,uint32_t elapsed);
typedef enum { PANEL_BENCH, PANEL_VERNIER, PANEL_LOCUS } PanelView;
typedef enum { PANEL_LOADED, PANEL_BUFFERED } PanelModel;

/* UI-side snapshot of base controls, not effective modulated frequencies.
   Hz: 50..15000. Peak: 0..1 travel (displayed as a 0..10 dial). */
typedef struct {
    float hp_hz, hp_peak, lp_hz, lp_peak;
    PanelModel model;
    int focus; /* 0 = idle; 1..4 = last knob edited */
} PanelFilter;

/* Relative clockwise-positive detents. False on invalid input or no detents.
   Updates focus even at an end stop. Publish edited values outside audio. */
bool panel_turn(PanelFilter *state, int knob, int detents, bool fine);

/* Draw a tightly packed rectangle in native uint16_t RGB565, row-major.
   (0,0,240,240) for the full view. Caller supplies w*h words; invalid
   snapshots or rectangles return false without touching the destination. */
bool panel_draw(uint16_t *pixels, int x, int y, int w, int h,
                PanelView view, const PanelFilter *state);

/* Legacy MS-20 coordinates and rack-specific display navigation. */
int bay_hit(int x, int y);
int bay_move(int jack_id, int column, int row);
int rack_hit(unsigned rack,int x,int y);
int rack_move(unsigned rack,int jack_id,int column,int row);
typedef struct {
    float volts[JACK_COUNT], hz, confidence, threshold;
    bool peak, gate, usb, linked, stable;
    unsigned rack;
} PanelSignals;
void rack_picker_draw(uint16_t *pixels,unsigned choice,unsigned active);
void rack_filter_draw(uint16_t *pixels,unsigned rack,const PanelFilter *filters);
void rack_module_header(uint16_t *pixels,unsigned rack);
void inspect_draw(uint16_t *pixels,const Cursor *c,const Patch *p,const PanelSignals *s);
void esp_draw(uint16_t *pixels,const Patch *p,const PanelSignals *s);
void recipe_draw(uint16_t *pixels,int index,bool discard);
void prefs_draw(uint16_t *pixels,bool low,bool ignore,bool coast,bool recall,bool feedback,const char *notice,int prompt);
bool bay_draw(uint16_t *pixels, int x, int y, int w, int h,
              const Cursor *cursor, const Patch *patch, bool gate);

typedef struct {
    const char *name;
    char value[12];
    float position;
} PanelKnob;
void module_draw(uint16_t *pixels, const char *title, const PanelKnob controls[4],
                 int focus, const float scope[216], bool gate);
void setup_draw(uint16_t *pixels,bool host,bool linked,bool esp,bool blocked,
                uint32_t peak_ticks,uint32_t overruns);
typedef struct {
    int channel, source, bpm, division, target, cc, tempo;
    bool programs, learning, running, locked, lost, transmit;
} PanelMidi;
void midi_draw(uint16_t *pixels,const PanelMidi *m,const char *group,const char *name);
/* Session percentages, independent of the AM20 v1 sound record. */
typedef struct { int character,drive,drift; } Analog;
void analog_draw(uint16_t *pixels,Analog a,bool enabled,bool travel,PanelModel model);

#endif
