#ifndef AMASS20_PATCH_H
#define AMASS20_PATCH_H
#include <stdbool.h>
#include <stdint.h>

/* Wire IDs; never infer these from screen coordinates. Zero means normal. */
enum Jack {
    NORMAL=0, BOTH_HZ=1, TWO_HZ, FREQ, AUDIO_IN, HP_CV, LP_CV, TOTAL, INITIAL,
    TRIG, TRIG1, CLOCK_IN, SAMPLE_IN, MOD_GAIN, MOD_IN, ESP_IN,
    KEY_CV=16, KEY_GATE, EG1, INV1, INV2, RAMP, PULSE, WHITE, PINK, HOLD,
    MOD_OUT, WHEEL, SWITCH, AMP, BAND, PITCH, FOLLOW, DETECT, AUDIO_OUT, JACK_COUNT
};
enum Kind { SOUND, BIPOLAR, POSITIVE, NEGATIVE, HZ_V, OCT_V, CUTOFF, CONTACT };
typedef struct {
    const char *id, *tag, *normal;
    enum Kind kind;
    float min, max;
} JackInfo;
extern const JackInfo jack[JACK_COUNT];
typedef struct { uint8_t from[KEY_CV]; } Patch;
static inline bool inlet(int j) { return j > NORMAL && j < KEY_CV; }
static inline bool outlet(int j) { return j >= KEY_CV && j < JACK_COUNT; }
bool patch_valid(const Patch *p);
bool patch_set(Patch *p, int input, int output, bool replace);

enum { PATCH_DEPTH=12, PATCH_GRID=0, PATCH_PROBE, PATCH_ROUTES, PATCH_VIEWS };
typedef struct {
    int focus, start, confirm;
    Patch history[PATCH_DEPTH];
    unsigned past, future;
    int view;
    bool trace;
    unsigned rack; /* Display context only. Never encoded with Patch. */
} Cursor;
enum Action { SELECT_JACK, PULL, CANCEL, UNDO, CLEAR, REDO=12 };
enum { CONFIRM_CLEAR=-1, CONFIRM_PULL=-2 }; /* positive: replace input ID */
void patch_step(Cursor *c,const Patch *p,int delta);
void focus_jack(Cursor *c, int j);
bool operate(Cursor *c, Patch *p, enum Action action);
#endif
