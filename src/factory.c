#include "factory.h"
#include <stddef.h>

/* Link lessons to existing slot IDs; they never consume user slots. */
const Recipe recipes[RECIPE_COUNT]={
    {0,LP_CV,"INIT","NO CABLES   EG2 CONTROLS LP","HOME   TURN K3 LEFT","HIGH NOTES LOSE THEIR EDGE"},
    {7,FREQ,"RANDOM STEPS","WHITE > SAMP   HOLD > FREQ","HOLD A KEY   EDIT SEL PULL FREQ","PITCH STOPS   FILTER STILL STEPS"},
    {36,TOTAL,"TALKING FILTER","WHEEL > TOTAL > BOTH FILTERS","TURN K4 WITH A KEY DOWN","TWO PEAKS MOVE LIKE VOWELS"},
    {13,TRIG,"CLOCKWORK","PULS > TRIG RESTARTS BOTH EGS","HOME   LFO   K1 SETS THE SPEED","THE MG SETS THE RHYTHM"},
    {15,ESP_IN,"WIND MACHINE","WHITE > INPUT   BAND > SIG","HOLD A KEY   GLO LFO   TURN K2","LOW CUT THINS THE RUSH OF AIR"},
    {6,LP_CV,"SCREAMING LEAD","WHEEL > LPF   PEAK AT MAXIMUM","START QUIET   HOLD KEY   TURN K4","FILTER SINGS WITHOUT OSCILLATORS"},
    {12,INITIAL,"SELF PLAYING","REV2 > GAIN KEEPS THE AMP OPEN","DRONE   EDIT SEL PULL GAIN","ONLY HELD KEYS NOW OPEN THE AMP"},
    {5,HP_CV,"DRUM CIRCUIT","EG2 SWEEPS A RESONANT HIGH PASS","TAP A KEY   HOME   TURN K1","CUTOFF TUNES THE DRUM BODY"},
    {4,TWO_HZ,"BROKEN RADIO","VCO2 RING USES THE VCO1 PULSE","HOME   EDIT   TURN K3","WIDTH CHANGES THE METALLIC TONE"},
    {16,TRIG,"EXTERNAL FOLLOWER","ESP CV > VCO12   TRIG > TRIG","GLO EDIT FOR USB   FEED ONE TONE","PITCH AND GATE FOLLOW THE INPUT"}
};

/* Full values rather than deltas against a moving init patch. Unspecified
   members are zero (including normalled inputs). Only slot 0 tracks init. */
typedef struct {
    char category[5],name[15],help[35];
    Sound sound;
} Program;

#define ESP_IDLE .gain=2,.low_cut=70,.high_cut=1600,.threshold=.08f,.cv_adjust=1
static const Program bank[]={
    {"KEYS","INITIAL", "PLAY A KEY THEN LOWER LP CUTOFF", { .mix1=0 }},
    {"BASS","BRASS TACK", "SHORT DECAY CLOSES LP AND AMP", {
        .wave1=2,.range1=1,.width=.32f,.mix1=.66f,
        .wave2=0,.range2=0,.interval=12,.mix2=.26f,
        .filters={50,.23f,340,.72f,PANEL_LOADED,0},.lp_eg=.51f,
        .attack2=.002f,.decay=.18f,.sustain=.43f,.release2=.13f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"PAD","TWIN TIDE", "HOLD FOR TWO SAWS 9 CENTS APART", {
        .wave1=1,.range1=2,.mix1=.52f,.wave2=0,.range2=1,.interval=.09f,.mix2=.52f,
        .filters={120,.33f,1550,.45f,PANEL_BUFFERED,0},.lp_mg=.16f,
        .attack2=.31f,.decay=.4f,.sustain=.81f,.release2=.82f,
        .mg_hz=.33f,.shape=.54f,ESP_IDLE }},
    {"LEAD","BENT REED", "EG1 SCOOPS UP THREE SEMITONES", {
        .wave1=0,.range1=2,.mix1=.74f,.wave2=2,.range2=2,.mix2=.25f,
        .filters={85,.21f,1850,.55f,PANEL_LOADED,0},.lp_eg=.16f,
        .pitch_eg=.05f,.attack1=.085f,.release1=.34f,
        .attack2=.024f,.decay=.23f,.sustain=.79f,.release2=.22f,
        .mg_hz=5,.shape=.5f,ESP_IDLE }},
    {"KEYS","TIN ORBIT", "TURN VCO1 WIDTH TO RESHAPE RING", {
        .wave1=2,.range1=2,.width=.17f,.wave2=3,.range2=2,.interval=5.4f,.mix2=.63f,
        .filters={330,.27f,5300,.31f,PANEL_BUFFERED,0},.hp_eg=.16f,
        .attack2=.003f,.decay=.56f,.sustain=.24f,.release2=.66f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    /* No mixer drive: let the two filter cores start their own oscillation. */
    {"PERC","SKIN AND AIR", "TAP FOR A FALL TO HP TONE 110 HZ", {
        .filters={110,1,1350,.26f,PANEL_BUFFERED,0},.hp_eg=.53f,
        .hold=.16f,.attack2=.002f,.decay=.185f,.sustain=.36f,.release2=.29f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"DEMO","LAMP WHISTLE", "WHEEL SWEEPS LP TONE 330-1320 HZ", {
        .filters={65,0,660,1,PANEL_LOADED,0},.lp_eg=.1f,.cables.from={[LP_CV]=WHEEL},
        .attack2=.09f,.decay=.32f,.sustain=.61f,.release2=.56f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"FX","GLASS DICE", "WHITE STEPS BEND PITCH AND LP", {
        .wave1=2,.range1=3,.width=.49f,.mix1=.55f,
        .filters={140,.35f,1550,.71f,PANEL_LOADED,0},.pitch_eg=.18f,.lp_eg=.32f,
        .attack2=.013f,.decay=.16f,.sustain=.72f,.release2=.17f,
        .mg_hz=6,.shape=.62f,ESP_IDLE,
        .cables.from={[CLOCK_IN]=PULSE,[SAMPLE_IN]=WHITE,[FREQ]=HOLD,[LP_CV]=HOLD} }},
    {"FX","PINK QUARRY", "PINK STEPS CARVE HP INTO NOISE", {
        .wave1=3,.mix1=.94f,.filters={1230,.81f,2800,.67f,PANEL_BUFFERED,0},.hp_eg=.66f,
        .attack2=.024f,.decay=.31f,.sustain=.78f,.release2=.35f,
        .mg_hz=9,.shape=.44f,ESP_IDLE,
        .cables.from={[CLOCK_IN]=PULSE,[SAMPLE_IN]=PINK,[HP_CV]=HOLD} }},
    {"KEYS","ANCHOR KEY", "TAP SWITCH AT C4 OR LOWER TO PIN", {
        .wave1=1,.range1=2,.mix1=.48f,.wave2=1,.range2=0,.mix2=.43f,
        .filters={56,.22f,2650,.57f,PANEL_BUFFERED,0},.lp_eg=.26f,
        .attack2=.13f,.decay=.25f,.sustain=.86f,.release2=.19f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,
        .cables.from={[CLOCK_IN]=SWITCH,[SAMPLE_IN]=KEY_CV,[TWO_HZ]=HOLD} }},
    {"LEAD","SHAKE HANDS", "WHEEL UP ADDS VIBRATO VIA MOD VCA", {
        .wave1=2,.range1=2,.width=.56f,.mix1=.51f,.glide=.085f,
        .filters={270,.46f,3150,.49f,PANEL_LOADED,0},.pitch_mg=.012f,.lp_mg=.14f,
        .attack2=.014f,.decay=.15f,.sustain=.77f,.release2=.21f,
        .mg_hz=5.5f,.shape=.5f,ESP_IDLE,
        .cables.from={[MOD_IN]=RAMP,[MOD_GAIN]=WHEEL,[TOTAL]=MOD_OUT} }},
    {"DEMO","SCISSORS", "HOLD KEY - SWITCH SQUEEZES BAND", {
        .wave1=1,.range1=1,.mix1=.64f,.wave2=2,.range2=1,.interval=7,.mix2=.34f,
        .filters={620,.55f,910,.68f,PANEL_BUFFERED,0},.hp_eg=.32f,.lp_eg=.27f,
        .attack1=.32f,.release1=.47f,.attack2=.019f,.decay=.2f,.sustain=.69f,.release2=.2f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,
        .cables.from={[TRIG1]=SWITCH,[HP_CV]=EG1,[LP_CV]=INV1} }},
    /* Reverse EG2 complements the amp envelope, even without keys. */
    {"FX","NIGHT CURRENT", "DRONE - HOLD KEY TO PARK SWEEP", {
        .wave1=0,.range1=0,.mix1=.52f,.wave2=0,.range2=0,.interval=7,.mix2=.33f,
        .filters={50,.3f,570,.73f,PANEL_LOADED,0},.lp_eg=.36f,
        .attack2=.07f,.decay=.2f,.sustain=.68f,.release2=.23f,
        .mg_hz=.47f,.shape=.37f,ESP_IDLE,
        .cables.from={[INITIAL]=INV2,[MOD_IN]=RAMP,[MOD_GAIN]=KEY_GATE,[LP_CV]=MOD_OUT} }},
    {"DEMO","MORSE BLOOM", "AUTO - MG PULSE GATES BOTH EGS", {
        .wave1=1,.range1=2,.mix1=.71f,.wave2=1,.range2=2,.mix2=.2f,
        .filters={90,.17f,690,.66f,PANEL_LOADED,0},.lp_mg=.29f,
        .pitch_eg=.029f,.attack1=.031f,.release1=.085f,
        .attack2=.005f,.decay=.076f,.sustain=.49f,.release2=.082f,
        .mg_hz=4,.shape=.39f,ESP_IDLE,.cables.from={[TRIG]=PULSE} }},
    {"BASS","COPPER COIL", "PULL OUT TO EXT TO BREAK FEEDBACK", {
        .wave1=1,.range1=1,.mix1=.49f,.wave2=1,.range2=0,.interval=-12,.mix2=.26f,
        .filters={84,.47f,580,.65f,PANEL_LOADED,0},.lp_eg=.31f,
        .attack2=.015f,.decay=.35f,.sustain=.64f,.release2=.26f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[AUDIO_IN]=AUDIO_OUT} }},
    {"FX","STEAM VENT", "EG1 FADES IN ESP BAND OF WHITE", {
        .filters={1650,.64f,6200,.48f,PANEL_BUFFERED,0},
        .delay=.055f,.attack1=.16f,.release1=.58f,
        .attack2=.004f,.decay=.4f,.sustain=.56f,.release2=.55f,
        .mg_hz=4,.shape=.5f,.gain=.86f,.low_cut=1100,.high_cut=4600,.threshold=.2f,.cv_adjust=1,
        .cables.from={[ESP_IN]=WHITE,[MOD_IN]=BAND,[AUDIO_IN]=MOD_OUT} }},
    /* Keep dry fundamental and tracked voices in different registers. */
    {"DEMO","ECHO LARYNX", "FEED ESP TONE FOR PITCH GATE LP", {
        .wave1=0,.range1=3,.mix1=.67f,.wave2=2,.range2=2,.interval=7,.mix2=.3f,
        .filters={75,.19f,410,.62f,PANEL_BUFFERED,0},.lp_eg=.42f,
        .attack2=.086f,.decay=.19f,.sustain=.78f,.release2=.18f,
        .mg_hz=4,.shape=.5f,.gain=1,.low_cut=60,.high_cut=1250,.threshold=.1f,.cv_adjust=1,
        .cables.from={[BOTH_HZ]=PITCH,[TRIG]=DETECT,[LP_CV]=FOLLOW,[AUDIO_IN]=AMP} }},

    /* 17-28: bass. Keep the low voice independent of the moving overtones. */
    {"BASS","DEEP WELL", "SLIDE ON A ROUND TRIANGLE SUB", {
        .wave1=0,.range1=1,.mix1=.66f,.glide=.16f,
        .filters={50,.52f,190,.28f,PANEL_BUFFERED,0},
        .attack2=.024f,.decay=.42f,.sustain=.82f,.release2=.26f,
        .mg_hz=3,.shape=.5f,ESP_IDLE }},
    {"BASS","LIME RIND", "RAISE WHEEL TO OPEN THE SQUELCH", {
        .wave1=1,.range1=2,.mix1=.92f,.glide=.044f,
        .filters={60,.25f,230,.89f,PANEL_LOADED,0},.lp_eg=.68f,.lp_mg=.16f,
        .attack2=.002f,.decay=.34f,.sustain=.5f,.release2=.095f,
        .mg_hz=2,.shape=.5f,ESP_IDLE,.cables.from={[TOTAL]=WHEEL} }},
    {"BASS","FELT PICK", "EG1 SHUTS THE PICK BEFORE DECAY", {
        .wave1=0,.range1=2,.mix1=.84f,.wave2=2,.range2=2,.mix2=.57f,
        .filters={72,.38f,380,.39f,PANEL_BUFFERED,0},.lp_eg=.4f,
        .attack1=.053f,.release1=.045f,.attack2=.002f,.decay=.46f,.sustain=.12f,.release2=.14f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[LP_CV]=INV1} }},
    {"BASS","RIVET PRESS", "HOLD FOR A PULSING OCTAVE BITE", {
        .wave1=2,.range1=1,.width=.18f,.mix1=.28f,.wave2=0,.range2=1,.mix2=.77f,
        .filters={50,.33f,61,.38f,PANEL_LOADED,0},.lp_eg=.62f,
        .attack2=.006f,.decay=.08f,.sustain=.76f,.release2=.12f,
        .mg_hz=3,.shape=.33f,ESP_IDLE,.cables.from={[LP_CV]=PULSE} }},
    {"BASS","SILT ENGINE", "TWIN LOW SAWS RUB 16 CENTS APART", {
        .wave1=1,.range1=1,.mix1=.67f,.wave2=0,.range2=0,.interval=.16f,.mix2=.53f,.cents=-8,
        .filters={50,.37f,1420,.31f,PANEL_BUFFERED,0},.lp_mg=.22f,
        .attack2=.061f,.decay=.75f,.sustain=.86f,.release2=.32f,
        .mg_hz=.82f,.shape=.27f,ESP_IDLE }},
    {"BASS","RUBBER HEEL", "STRIKE FOR A QUICK OCTAVE DROP", {
        .wave1=2,.range1=1,.width=.47f,.mix1=.73f,.wave2=1,.range2=1,.mix2=.27f,
        .filters={55,.43f,480,.59f,PANEL_LOADED,0},.pitch_eg=.2f,.lp_eg=.27f,
        .attack1=.049f,.release1=.16f,.attack2=.003f,.decay=.24f,.sustain=.25f,.release2=.067f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[FREQ]=INV1} }},
    {"BASS","BOWED OAK", "HOLD TO DRAW OUT THE FIFTH", {
        .wave1=0,.range1=1,.mix1=.62f,.wave2=0,.range2=1,.interval=7,.mix2=.44f,
        .filters={50,.46f,1280,.48f,PANEL_BUFFERED,0},.lp_eg=.33f,
        .delay=.055f,.attack1=.61f,.release1=.25f,.attack2=.18f,.decay=.45f,.sustain=.79f,.release2=.44f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[LP_CV]=EG1} }},
    {"BASS","SPLIT PEPPER", "SWITCH TAKES THE BARK OFF", {
        .wave1=2,.range1=2,.width=.66f,.mix1=.73f,.wave2=1,.range2=0,.mix2=.24f,
        .filters={95,.54f,345,.7f,PANEL_BUFFERED,0},.lp_eg=.32f,
        .attack1=.074f,.release1=.12f,.attack2=.006f,.decay=.17f,.sustain=.64f,.release2=.1f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[TRIG1]=SWITCH,[LP_CV]=INV1} }},
    {"BASS","WORM GEAR", "MG ROCKS THE LOW PASSBAND", {
        .wave1=1,.range1=1,.mix1=.72f,.wave2=2,.range2=1,.interval=7,.mix2=.38f,
        .filters={95,.67f,435,.78f,PANEL_LOADED,0},.hp_mg=.29f,.lp_mg=.43f,
        .attack2=.013f,.decay=.24f,.sustain=.75f,.release2=.14f,
        .mg_hz=2.5f,.shape=.75f,ESP_IDLE }},
    {"BASS","TAR STRING", "LET THE MUTED NOTE DIE AWAY", {
        .wave1=1,.range1=1,.mix1=.63f,.wave2=1,.range2=0,.mix2=.44f,
        .filters={55,.48f,120,.58f,PANEL_LOADED,0},.lp_eg=.31f,.pitch_eg=.012f,
        .attack1=.026f,.release1=.12f,.attack2=.009f,.decay=.77f,.release2=.23f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"BASS","JUNCTION BOX", "PULSE WIDTH CHANGES RING GROWL", {
        .wave1=2,.range1=1,.width=.24f,.mix1=.41f,.wave2=3,.range2=1,.interval=.07f,.mix2=.46f,
        .filters={68,.4f,1180,.52f,PANEL_LOADED,0},.lp_eg=.24f,
        .attack2=.004f,.decay=.68f,.sustain=.56f,.release2=.18f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"BASS","GUTTER FUNK", "EACH KEY SAMPLES A NEW ACCENT", {
        .wave1=2,.range1=2,.width=.09f,.mix1=.5f,.wave2=2,.range2=1,.interval=12,.mix2=.23f,
        .filters={80,.3f,560,.81f,PANEL_BUFFERED,0},.lp_mg=.31f,.lp_eg=.33f,
        .attack2=.004f,.decay=.095f,.sustain=.35f,.release2=.086f,
        .mg_hz=2.7f,.shape=.52f,ESP_IDLE,
        .cables.from={[SAMPLE_IN]=RAMP,[CLOCK_IN]=KEY_GATE,[TOTAL]=HOLD} }},

    /* 29-36: leads. */
    {"LEAD","HONEY ARC", "JOIN NOTES FOR A LONG GLIDE", {
        .wave1=2,.range1=2,.mix1=.53f,.glide=.34f,
        .filters={76,.26f,780,.36f,PANEL_LOADED,0},.lp_eg=.36f,
        .attack2=.061f,.decay=.72f,.sustain=.52f,.release2=.35f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"LEAD","KESTREL", "HOLD UNTIL THE VIBRATO FLIES IN", {
        .wave1=0,.range1=3,.mix1=.86f,.wave2=2,.range2=3,.mix2=.11f,
        .filters={310,.34f,3300,.45f,PANEL_BUFFERED,0},.pitch_mg=.009f,
        .delay=.23f,.attack1=.41f,.release1=.32f,.attack2=.077f,.decay=.17f,.sustain=.74f,.release2=.4f,
        .mg_hz=5.8f,.shape=.5f,ESP_IDLE,.cables.from={[MOD_IN]=RAMP,[TOTAL]=MOD_OUT} }},
    {"LEAD","NEON FIFTH", "WHEEL SWEEPS THE TWIN SAWS", {
        .wave1=1,.range1=2,.mix1=.61f,.wave2=0,.range2=1,.interval=7.02f,.mix2=.51f,
        .filters={385,.35f,6800,.66f,PANEL_BUFFERED,0},.lp_eg=.25f,
        .attack2=.005f,.decay=.14f,.sustain=.82f,.release2=.22f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[LP_CV]=WHEEL} }},
    {"LEAD","HOLLOW CANE", "PRESS SWITCH FOR AN UPWARD CURL", {
        .wave1=2,.range1=2,.width=.75f,.mix1=.81f,.wave2=1,.range2=2,.mix2=.25f,
        .filters={580,.55f,1900,.59f,PANEL_LOADED,0},.pitch_eg=1.f/60,.cents=100,
        .attack1=.17f,.release1=.19f,.attack2=.014f,.decay=.21f,.sustain=.55f,.release2=.24f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[TRIG1]=SWITCH} }},
    {"LEAD","FANFARE", "SLOW EG1 FOR A BRASS SWELL", {
        .wave1=1,.range1=2,.mix1=.68f,.wave2=0,.range2=2,.interval=-.06f,.mix2=.42f,
        .filters={110,.24f,4900,.41f,PANEL_LOADED,0},.lp_eg=.43f,.pitch_eg=.006f,
        .attack1=.31f,.release1=.29f,.attack2=.195f,.decay=.32f,.sustain=.81f,.release2=.29f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[LP_CV]=EG1} }},
    {"LEAD","BIT SKIP", "MG PULSE JUMPS A PERFECT FIFTH", {
        .wave1=2,.range1=2,.width=.41f,.mix1=.58f,
        .filters={190,.32f,6600,.28f,PANEL_BUFFERED,0},.pitch_eg=7.f/60,
        .attack2=.003f,.decay=.48f,.sustain=.55f,.release2=.075f,
        .mg_hz=7,.shape=.6f,ESP_IDLE,.cables.from={[FREQ]=PULSE} }},
    {"LEAD","VELVET TINE", "TAP FOR A BELL HOLD FOR A FLUTE", {
        .wave1=0,.range1=2,.mix1=.84f,.wave2=2,.range2=3,.interval=7,.mix2=.58f,
        .filters={87,.18f,820,.38f,PANEL_BUFFERED,0},.lp_eg=.42f,
        .attack1=.29f,.release1=.5f,.attack2=.004f,.decay=.42f,.sustain=.4f,.release2=.67f,
        .mg_hz=4,.shape=.5f,ESP_IDLE,.cables.from={[LP_CV]=INV1} }},
    {"LEAD","RADIO VOWEL", "SWEEP WHEEL FOR A TALKING TONE", {
        .wave1=1,.range1=2,.mix1=.73f,.wave2=2,.range2=1,.mix2=.36f,
        .filters={700,.75f,1630,.76f,PANEL_LOADED,0},.hp_mg=.19f,.lp_mg=.09f,
        .attack2=.012f,.decay=.12f,.sustain=.68f,.release2=.17f,
        .mg_hz=2,.shape=.5f,ESP_IDLE,.cables.from={[TOTAL]=WHEEL} }},

    /* 37-43: single-voice pads. Leave time for the colour to change after attack. */
    {"PAD","LOW CLOUD", "LET THE LOW OCTAVES ROLL IN", {
        .wave1=0,.range1=1,.mix1=.71f,.wave2=1,.range2=1,.interval=-.04f,.mix2=.27f,
        .filters={54,.37f,480,.45f,PANEL_LOADED,0},.lp_mg=.26f,
        .attack2=1.42f,.decay=.82f,.sustain=.86f,.release2=2.4f,
        .mg_hz=.24f,.shape=.45f,ESP_IDLE }},
    {"PAD","SILK LOOM", "HOLD AS THE DETUNED STRINGS OPEN", {
        .wave1=1,.range1=2,.mix1=.59f,.wave2=0,.range2=1,.interval=-.13f,.mix2=.52f,.cents=6,
        .filters={210,.33f,6500,.34f,PANEL_BUFFERED,0},.lp_eg=.38f,
        .attack1=2.65f,.release1=1.3f,.attack2=.69f,.decay=1.2f,.sustain=.82f,.release2=1.82f,
        .mg_hz=.37f,.shape=.5f,ESP_IDLE,.cables.from={[LP_CV]=EG1} }},
    {"PAD","STONE CHOIR", "WHEEL MOVES THE CHOIR FORMANT", {
        .wave1=2,.range1=2,.width=.32f,.mix1=.53f,.wave2=0,.range2=2,.interval=7,.mix2=.4f,
        .filters={390,.65f,1230,.67f,PANEL_LOADED,0},.lp_mg=.2f,.hp_eg=.14f,
        .attack2=.91f,.decay=.54f,.sustain=.76f,.release2=2.7f,
        .mg_hz=.44f,.shape=.38f,ESP_IDLE,.cables.from={[HP_CV]=WHEEL} }},
    {"PAD","TIDAL GLASS", "RING SHIMMERS OVER A HIGH ROOT", {
        .wave1=0,.range1=3,.width=.06f,.mix1=.57f,.wave2=3,.range2=3,.interval=7.11f,.mix2=.38f,
        .filters={330,.27f,3900,.45f,PANEL_BUFFERED,0},.lp_mg=.29f,
        .attack2=1.84f,.decay=.89f,.sustain=.73f,.release2=2.16f,
        .mg_hz=.33f,.shape=.61f,ESP_IDLE }},
    {"PAD","MOTH WINGS", "MG FLUTTER DEEPENS AS YOU HOLD", {
        .wave1=2,.range1=1,.width=.57f,.mix1=.48f,.wave2=2,.range2=2,.interval=.11f,.mix2=.54f,
        .filters={90,.32f,980,.63f,PANEL_BUFFERED,0},.lp_mg=.46f,
        .attack1=1.95f,.release1=.82f,.attack2=.52f,.decay=1,.sustain=.76f,.release2=1.49f,
        .mg_hz=3.4f,.shape=.36f,ESP_IDLE,.cables.from={[MOD_IN]=RAMP,[TOTAL]=MOD_OUT} }},
    {"PAD","SALT AIR", "PINK SURF FADES IN BEHIND THE KEY", {
        .wave1=0,.range1=2,.mix1=.66f,.wave2=1,.range2=2,.mix2=.16f,
        .filters={126,.28f,2400,.43f,PANEL_LOADED,0},.lp_mg=.28f,
        .delay=.36f,.attack1=2.4f,.release1=1.2f,.attack2=1.12f,.decay=.64f,.sustain=.8f,.release2=2.4f,
        .mg_hz=.41f,.shape=.5f,.gain=.38f,.low_cut=450,.high_cut=3400,.threshold=.1f,.cv_adjust=1,
        .cables.from={[ESP_IN]=PINK,[MOD_IN]=BAND,[AUDIO_IN]=MOD_OUT} }},
    {"PAD","EMBER VAULT", "HOLD SWITCH TO DARKEN THE FIFTH", {
        .wave1=1,.range1=1,.mix1=.65f,.wave2=1,.range2=0,.interval=7.03f,.mix2=.33f,
        .filters={78,.36f,310,.54f,PANEL_LOADED,0},.lp_eg=.34f,.hp_mg=.25f,
        .attack1=.56f,.release1=.94f,.attack2=.74f,.decay=.37f,.sustain=.74f,.release2=1.85f,
        .mg_hz=.56f,.shape=.68f,ESP_IDLE,.cables.from={[TRIG1]=SWITCH,[LP_CV]=INV1} }},

    /* 44-47: keyed percussion and effects. */
    /* Sweep the resonator with EG2 so a short gate can't reverse the drop. */
    {"PERC","BOOT PRINT", "TAP FOR A FALLING LP KICK", {
        .wave1=0,.range1=1,.mix1=.77f,
        .filters={50,.32f,52,.93f,PANEL_BUFFERED,0},.lp_eg=.28f,
        .hold=.16f,.attack2=.001f,.decay=.38f,.release2=.27f,
        .mg_hz=4,.shape=.5f,ESP_IDLE }},
    {"PERC","SNAP WIRE", "EG1 CUTS THE NOISE OFF THE DRUM", {
        .wave1=0,.range1=2,.mix1=.68f,.filters={152,.53f,7800,.29f,PANEL_BUFFERED,0},
        .attack1=.155f,.release1=.1f,.hold=.12f,.attack2=.001f,.decay=.24f,.release2=.14f,
        .mg_hz=4,.shape=.5f,.gain=.82f,.low_cut=1150,.high_cut=5000,.threshold=.1f,.cv_adjust=1,
        .cables.from={[ESP_IN]=WHITE,[MOD_IN]=BAND,[MOD_GAIN]=INV1,[AUDIO_IN]=MOD_OUT} }},
    {"FX","ORBITAL LIFT", "HOLD FOR A TWO OCTAVE LAUNCH", {
        .wave1=1,.range1=3,.mix1=.6f,.wave2=3,.range2=2,.interval=8.6f,.mix2=.3f,
        .filters={195,.52f,1940,.73f,PANEL_LOADED,0},.pitch_eg=.4f,.lp_mg=.37f,
        .delay=.09f,.attack1=1.07f,.release1=.69f,.attack2=.16f,.decay=.48f,.sustain=.71f,.release2=.81f,
        .mg_hz=8.7f,.shape=.17f,ESP_IDLE }},
    {"FX","ICE TELEGRAPH", "HOLD FOR RANDOM WHISTLE STEPS", {
        .filters={450,.25f,2180,1,PANEL_BUFFERED,0},.lp_eg=.17f,
        .attack2=.021f,.decay=.47f,.sustain=.54f,.release2=.59f,
        .mg_hz=11,.shape=.71f,ESP_IDLE,
        .cables.from={[CLOCK_IN]=PULSE,[SAMPLE_IN]=WHITE,[LP_CV]=HOLD} }},
    /* F49–F63. Each patch exercises its rack's control input. */
    {"RACK","BENT GLASS","TRI SWEEPS THE FOLDS",{
        .range1=2,.width=.33f,.mix1=.72f,.range2=1,.interval=7,.mix2=.11f,
        .filters={110,.2f,3300,.34f,PANEL_LOADED,0},.attack2=.035f,.decay=.3f,.sustain=.7f,.release2=.26f,
        .mg_hz=1.6f,.shape=.42f,.cables.from={[MOD_GAIN]=RAMP},ESP_IDLE}},
    {"RACK","LUNAR DUST","WHITE STEPS SET THE PM INDEX",{
        .range1=2,.width=.72f,.mix1=.69f,.wave2=1,.range2=2,.interval=.08f,
        .filters={80,.14f,5600,.24f,PANEL_BUFFERED,0},.attack2=.003f,.decay=.3f,.sustain=.57f,.release2=.36f,
        .mg_hz=8,.shape=.5f,.cables.from={[CLOCK_IN]=PULSE,[SAMPLE_IN]=WHITE,[MOD_GAIN]=HOLD},ESP_IDLE}},
    {"RACK","TOOTH BELT","RISING EG1 DRIVES SYNC RATIO",{
        .wave1=1,.range1=1,.width=.21f,.mix1=.81f,.range2=0,.interval=7,.mix2=.17f,
        .filters={58,.17f,2150,.53f,PANEL_LOADED,0},.attack1=.24f,.attack2=.009f,.decay=.43f,.sustain=.68f,.release2=.09f,
        .mg_hz=4,.shape=.5f,.cables.from={[MOD_GAIN]=INV1},ESP_IDLE}},
    {"RACK","TIDAL BASS","PULSE CHOPS THE OCTAVE DIVIDER",{
        .wave1=1,.range1=2,.width=.4f,.mix1=.87f,.wave2=1,.range2=0,.mix2=.14f,
        .filters={50,.26f,610,.55f,PANEL_LOADED,0},.lp_eg=.19f,.attack2=.004f,.decay=.18f,.sustain=.82f,.release2=.12f,
        .mg_hz=4,.shape=.6f,.cables.from={[MOD_GAIN]=PULSE},ESP_IDLE}},
    {"RACK","HIGH LOFT","SLOW TRI OPENS THE UPPER STOPS",{
        .range1=3,.width=.6f,.mix1=.68f,.range2=2,.interval=7,.mix2=.22f,
        .filters={420,.24f,2400,.24f,PANEL_BUFFERED,0},.attack2=.42f,.decay=.44f,.sustain=.86f,.release2=.94f,
        .mg_hz=1.3f,.shape=.51f,.cables.from={[MOD_GAIN]=RAMP},ESP_IDLE}},
    {"RACK","GILT EDGE","EG1 BRINGS OUT THE METAL PARTIAL",{
        .range1=3,.width=.28f,.mix1=.75f,.range2=2,.interval=4,
        .filters={365,.34f,6800,.19f,PANEL_BUFFERED,0},.attack1=.041f,.attack2=.002f,.decay=.55f,.sustain=.38f,.release2=.68f,
        .mg_hz=4,.shape=.5f,.cables.from={[MOD_GAIN]=INV1},ESP_IDLE}},
    {"RACK","FELT BRIDGE","EG2 RELEASES THE STRING DAMPER",{
        .wave1=3,.range1=2,.width=.74f,.mix1=.92f,.range2=1,
        .filters={320,.44f,4650,.49f,PANEL_BUFFERED,0},.attack2=.003f,.decay=.59f,.sustain=.71f,.release2=.3f,
        .mg_hz=3,.shape=.5f,.cables.from={[MOD_GAIN]=INV2},ESP_IDLE}},
    {"RACK","WIND COLUMN","MG PULSE INTERRUPTS THE AIR",{
        .wave1=1,.range1=2,.width=.76f,.mix1=.92f,.range2=1,.interval=.04f,.mix2=.08f,
        .filters={190,.41f,3100,.52f,PANEL_LOADED,0},.attack2=.055f,.decay=.26f,.sustain=.83f,.release2=.23f,
        .mg_hz=5,.shape=.3f,.cables.from={[MOD_GAIN]=PULSE},ESP_IDLE}},
    {"RACK","OPEN MOUTH","RAMP SHAPES THE VOWEL",{
        .range1=1,.width=.26f,.mix1=.75f,.range2=1,.interval=7,.mix2=.09f,
        .filters={600,.48f,1670,.52f,PANEL_LOADED,0},.attack2=.07f,.decay=.4f,.sustain=.76f,.release2=.44f,
        .mg_hz=2.1f,.shape=.23f,.cables.from={[MOD_GAIN]=RAMP},ESP_IDLE}},
    {"RACK","DARK BRONZE","MG PULSE CHANGES THE METAL MASS",{
        .range1=1,.width=.55f,.mix1=.79f,.range2=2,.interval=3,
        .filters={110,.3f,2900,.33f,PANEL_LOADED,0},.attack2=.003f,.decay=.84f,.sustain=.34f,.release2=.75f,
        .mg_hz=3,.shape=.55f,.cables.from={[MOD_GAIN]=PULSE},ESP_IDLE}},
    {"RACK","BIT SPLICE","RAMP TILTS THE XOR COMPARATOR",{
        .wave1=1,.range1=2,.width=.15f,.mix1=.64f,.wave2=1,.range2=1,.interval=5,.mix2=.15f,
        .filters={130,.12f,1660,.56f,PANEL_LOADED,0},.attack2=.012f,.decay=.15f,.sustain=.72f,.release2=.13f,
        .mg_hz=7,.shape=.64f,.cables.from={[MOD_GAIN]=RAMP},ESP_IDLE}},
    {"RACK","WARP THREAD","PULSE FLIPS THE SAMPLE CLOCK RATE",{
        .wave1=1,.range1=1,.width=.08f,.mix1=.85f,.range2=2,.interval=8,
        .filters={62,.32f,4500,.38f,PANEL_BUFFERED,0},.attack2=.015f,.decay=.39f,.sustain=.86f,.release2=.27f,
        .mg_hz=6,.shape=.45f,.cables.from={[MOD_GAIN]=PULSE},ESP_IDLE}},
    {"RACK","CHALK STAIRS","PULSE SWITCHES STEP RESOLUTION",{
        .wave1=1,.range1=3,.mix1=.78f,.range2=1,.interval=7,.mix2=.16f,
        .filters={165,.22f,4600,.31f,PANEL_BUFFERED,0},.attack2=.09f,.decay=.25f,.sustain=.53f,.release2=.19f,
        .mg_hz=10,.shape=.32f,.cables.from={[MOD_GAIN]=PULSE},ESP_IDLE}},
    {"RACK","COAL PULSE","PULSE PLUCKS THE LOW PASS GATE",{
        .wave1=1,.range1=2,.width=.39f,.mix1=.87f,.range2=2,.interval=7,
        .filters={135,.27f,2660,.37f,PANEL_LOADED,0},.attack2=.005f,.decay=.36f,.sustain=.85f,.release2=.49f,
        .mg_hz=6.4f,.shape=.65f,.cables.from={[MOD_GAIN]=PULSE},ESP_IDLE}},
    {"RACK","NIGHT FLOCK","RAMP SPREADS THE TRIANGLE CLOUD",{
        .range1=2,.width=.17f,.mix1=.92f,.range2=0,.interval=7,.mix2=.18f,
        .filters={220,.15f,2200,.32f,PANEL_BUFFERED,0},.attack2=.24f,.decay=.55f,.sustain=.88f,.release2=.96f,
        .mg_hz=.8f,.shape=.35f,.cables.from={[MOD_GAIN]=RAMP},ESP_IDLE}}
};
_Static_assert(sizeof bank/sizeof *bank==FACTORY_COUNT,"factory count mismatch");

unsigned factory_rack(unsigned index)
{
    if (index>=FACTORY_COUNT) return RACK_COUNT;
    return index<CLASSIC_COUNT?RACK_CLASSIC:index-CLASSIC_COUNT+1;
}

bool factory_load(unsigned index,Sound *dst)
{
    if (!dst || index>=FACTORY_COUNT) return false;
    *dst=index?bank[index].sound:initial_sound();
    return true;
}

const char *factory_name(unsigned index)
{
    return index<FACTORY_COUNT?bank[index].name:NULL;
}

const char *factory_help(unsigned index)
{
    return index<FACTORY_COUNT?bank[index].help:NULL;
}

const char *factory_category(unsigned index)
{
    return index<FACTORY_COUNT?bank[index].category:NULL;
}
