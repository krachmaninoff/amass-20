#include "rack.h"
#include <math.h>

/* Family resemblances, not hardware model claims. */
const char *const rack_family[RACK_COUNT]={
    [RACK_CLASSIC]="KORG MS-20 / SUBTRACTIVE",
    [RACK_FOLD]="BUCHLA STYLE COMPLEX OSCILLATOR",
    [RACK_PHASE]="DX STYLE DIGITAL FM SYNTH",
    [RACK_SYNC]="PROPHET STYLE SYNC LEAD",
    [RACK_SUB]="SH-101 STYLE MONO BASS",
    [RACK_CHOIR]="HAMMOND STYLE TONEWHEEL ORGAN",
    [RACK_BELL]="ADDITIVE BELL SYNTH",
    [RACK_PLUCK]="KARPLUS-STRONG STYLE STRING MODEL",
    [RACK_REED]="WAVEGUIDE WOODWIND MODEL",
    [RACK_VOWEL]="FOF STYLE VOCAL SYNTH",
    [RACK_GONG]="WEST COAST COMPLEX OSCILLATOR",
    [RACK_LOGIC]="CMOS LOGIC SYNTH",
    [RACK_CLOCK]="MODULAR SAMPLE AND HOLD SYNTH",
    [RACK_STEPS]="LOW BIT DIGITAL SYNTH",
    [RACK_GATE]="BUCHLA STYLE PLUCKED SYNTH",
    [RACK_SWARM]="ANALOG STRING ENSEMBLE STYLE"
};

/* An unassigned signal source means the second oscillator, before its mixer.
   All external sources read the same one-sample-old taps as the main patch. */
const RackSpec racks[RACK_COUNT]={
    [RACK_CLASSIC]={"MS-20","DUAL VCO   HP TO LP","TRY GLASS DICE   PULL FREQ",
        "SIG","CTRL","VCA",0,INV1,0xffb54b,"0123456701234567"},
    [RACK_FOLD]={"PRISM","WEST COAST FOLDER","TRI TO FOLDS FOR MOVING OVERTONES",
        "DRIVE","FOLDS","FOLD",0,INV1,0xff9960,"0486303696303695"},
    [RACK_PHASE]={"ORBIT","PHASE MODULATION","TRI TO INDEX FOR CYCLIC PM",
        "MOD","INDEX","PM",0,INV1,0x88cffb,"4798413689742134"},
    [RACK_SYNC]={"RATCHET","HARD SYNC PAIR","WHEEL TO RATIO FOR SYNC SWEEPS",
        "BEND","RATIO","SYNC",0,INV2,0xf6da73,"0135703570135703"},
    [RACK_SUB]={"ANCHOR","OCTAVE DIVIDER","PULS TO DEPTH FOR OCTAVE CHOPS",
        "CROSS","DEPTH","SUB",0,INV1,0xff8575,"8888888811111111"},
    [RACK_CHOIR]={"CHANCEL","DRAWBAR PARTIALS","TRI TO STOPS FOR MOVING PARTIALS",
        "CHIME","STOPS","ORGAN",0,INV1,0xe6b3ff,"4686796532313245"},
    [RACK_BELL]={"ALLOY","INHARMONIC PARTIALS","REV1 TO STRIK FOR A BRIGHT SUSTAIN",
        "BEND","STRIK","BELL",0,INV2,0xf6bd72,"4918362726453645"},
    [RACK_PLUCK]={"TRESTLE","EXCITED STRING LOOP","PINK TO EXCIT FOR A BOWED STRING",
        "EXCIT","DECAY","WIRE",WHITE,INV1,0x7be6ae,"0948263746554545"},
    [RACK_REED]={"CANE","REED AND BORE","TRI TO AIR FOR BREATH PULSES",
        "BRETH","AIR","BORE",PINK,INV1,0xded676,"3457898853212345"},
    [RACK_VOWEL]={"THROAT","FORMANT OSCILLATOR","WHEEL TO MOUTH FOR VOWEL SWEEPS",
        "THRU","MOUTH","VOX",0,INV2,0xfa98b3,"4837162727454545"},
    [RACK_GONG]={"GONG","CROSS MODULATED PAIR","WHEEL TO MASS FOR BENT SIDEBANDS",
        "BEND","MASS","METAL",0,INV1,0x9bdad7,"4850294762418563"},
    [RACK_LOGIC]={"RELAY","PULSE LOGIC MATRIX","TRI TO B FOR SLOW LOGIC FLIPS",
        "B","BIAS","XOR",0,INV2,0xc0ee73,"1188111888118811"},
    [RACK_CLOCK]={"LOOM","CLOCKED AUDIO SAMPLER","WHEEL TO RATE FOR GRAINY PITCH",
        "SOUND","RATE","LATCH",0,INV1,0x91b3ff,"2222555588881111"},
    [RACK_STEPS]={"TERRACE","VOLTAGE QUANTIZER","PULS TO BITS FOR TWO RESOLUTIONS",
        "ADD","BITS","STAIR",0,INV2,0xffb369,"0022446688664422"},
    [RACK_GATE]={"EMBER","DYNAMIC LOW PASS GATE","PULS TO OPEN FOR CLOCKED PLUCKS",
        "FEED","OPEN","LPG",0,INV1,0xfc8d78,"0988766544332211"},
    [RACK_SWARM]={"MURMUR","DETUNED TRIANGLE CLOUD","TRI TO SPACE FOR MOVING BEATS",
        "DRIFT","SPACE","FLOCK",0,INV1,0x78dfdf,"2457864323457874"}
};

const char *rack_tag(unsigned id,int j)
{
    if (id && id<RACK_COUNT) {
        if (j==MOD_IN) return racks[id].signal;
        if (j==MOD_GAIN) return racks[id].control;
        if (j==MOD_OUT) return racks[id].output;
    }
    return jack[j].tag;
}

const char *rack_normal(unsigned id,int j)
{
    if (id && id<RACK_COUNT) {
        if (j==MOD_GAIN) return jack[racks[id].normal_control].tag;
        if (j==MOD_IN) return racks[id].normal_signal?jack[racks[id].normal_signal].tag:"OSC 2";
    }
    return jack[j].normal;
}

static float wrap(float x) { return x-floorf(x); }
static float triangle(float p) { return 1-4*fabsf(p-.5f); }
/* Parabolic sine approximation with peak correction. No trig calls or tables. */
static float sine(float phase)
{
    float x=2*wrap(phase)-1;
    float y=4*x*(1-fabsf(x));
    return y*(.775f+.225f*fabsf(y));
}
static float saturate(float x) { return x/(1+fabsf(x)); }
static float partial(float p,float step,float ratio)
{
    float gain=fminf(1,10*(.45f-step*ratio));
    return gain>0?gain*sine(p*ratio):0;
}

/* Fractional read, write once per tick. Bound the return gain and remove
   high frequencies on each trip. At very low notes the loop folds up octaves. */
static float bore(RackState *s,const RackFrame *f,bool string)
{
    float period=1/fmaxf(f->step,1.f/4096);
    for (int i=0;i<4 && period>510;++i) period*=.5f;
    float pos=period-.5f;
    unsigned n=(unsigned)pos;
    float a=s->delay[(s->head-n)&511],b=s->delay[(s->head-n-1)&511];
    float reflected=(a+(pos-n)*(b-a))*(1.f/16384);
    float damp=.5f*(reflected+s->last);
    s->last=reflected;
    float pressure=.15f+.85f*f->control;
    float drive=string?(.07f+.22f*f->width)*f->one+.065f*f->signal:
        saturate(pressure*(.74f*f->one+.12f*f->signal)-.65f*damp);
    float y=string?drive+(.74f+.249f*pressure)*damp:
        .72f*drive+(.24f+.46f*f->width)*damp;
    s->delay[s->head]=(int16_t)(fminf(32767,fmaxf(-32768,y*16384)));
    s->head=(s->head+1)&511;
    return string?saturate(2*y):1.55f*y;
}

float rack_sample(RackState *s,const RackFrame *f)
{
    float p=f->p, d=f->step, a=f->one, b=f->signal, cv=f->control, w=f->width;
    float y=0;
    switch (s->id) {
    case RACK_FOLD:
        y=triangle(wrap(.5f+(.35f+.8f*cv+w)*(a+.32f*b)));
        break;
    case RACK_PHASE:
        y=sine(p+(.04f+cv*(.18f+.36f*w))*b*fmaxf(0,1-2*d)+.05f*a);
        break;
    case RACK_SYNC: {
        float rate=fminf(.45f,d*(1.25f+cv*3+2*w+.2f*b));
        if (p<s->last) s->phase=0;
        s->last=p;
        y=triangle(s->phase);
        s->phase=wrap(s->phase+rate);
        break;
    }
    case RACK_SUB:
        if (p<s->last) s->edge=!s->edge;
        s->last=p;
        y=(.42f+.48f*cv)*triangle(.5f*p+(s->edge?.5f:0))+.16f*b+.2f*w*a;
        break;
    case RACK_CHOIR:
        y=.62f*sine(p)+(.12f+.25f*w)*partial(p,d,2)+cv*(.22f*partial(p,d,3)+.15f*partial(p,d,5))+.16f*b;
        break;
    case RACK_BELL:
        s->phase=wrap(s->phase+fminf(.45f,d*(2.71f+.33f*w+.16f*b)));
        y=.48f*sine(p)+(.18f+.39f*cv)*sine(s->phase)+.16f*partial(p,d,4);
        break;
    case RACK_PLUCK: case RACK_REED:
        y=bore(s,f,s->id==RACK_PLUCK);
        break;
    case RACK_VOWEL: {
        float ratio=fminf(12,(470+1550*cv+680*w)/fmaxf(1,d*f->rate));
        y=.38f*sine(p)+(1-p)*sine(p*ratio+.12f*b);
        break;
    }
    case RACK_GONG:
        s->phase=wrap(s->phase+fminf(.45f,d*(1.4142f+.25f*b+.16f*s->last)));
        y=sine(p+(.07f+.22f*cv+.15f*w)*sine(s->phase));
        s->last=y;
        break;
    case RACK_LOGIC: {
        float threshold=.36f*(cv-.5f)+.15f*w;
        float bit=(a>threshold)!=(b>0)?1.f:-1.f;
        s->last+=.34f*(bit-s->last);
        y=(.38f+.36f*cv)*s->last+.32f*a;
        break;
    }
    case RACK_CLOCK:
        s->phase+=fminf(.48f,d*(2+10*cv+5*w));
        if (s->phase>=1) { s->phase-=1; s->last=.78f*a+.34f*b; }
        y=s->last;
        break;
    case RACK_STEPS: {
        float steps=2+floorf(6*cv+5*w);
        y=roundf((.66f*a+.28f*b)*steps)/steps;
        break;
    }
    case RACK_GATE:
        s->memory+=(cv-s->memory)*(cv>s->memory?.009f:.00045f);
        s->last+=(.72f*a+.38f*b-s->last)*(.012f+(.15f+.7f*w)*s->memory*s->memory);
        y=s->last*(.15f+.98f*s->memory);
        break;
    case RACK_SWARM: {
        float spread=.002f+.017f*cv+.012f*w;
        s->phase=wrap(s->phase+d*(1+spread+.003f*b));
        s->phase_b=wrap(s->phase_b+d*(1-spread*.79f));
        y=.33f*(triangle(s->phase)+triangle(s->phase_b)+a);
        break;
    }
    default: break;
    }
    return fminf(1,fmaxf(-1,y));
}
