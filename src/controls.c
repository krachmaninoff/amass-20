#include "controls.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>

const char *const pages[PAGES]={"OSCILLATOR 1","OSCILLATOR 2","PITCH CONTROL","FILTER MODULATION",
                                "EG1 AND EG2 HOLD","ENVELOPE 2","MG AND ESP","ESP AND FILTER TYPE"};
static const char *const waves1[]={"TRI","SAW","PULSE","NOISE"};
static const char *const waves2[]={"SAW","SQUARE","PULSE","RING"};
static const char *const feet1[]={"32 FT","16 FT","8 FT","4 FT"};
static const char *const feet2[]={"16 FT","8 FT","4 FT","2 FT"};
static const char *const models[]={"EARLY","LATE"};
typedef struct {
    const char *name;
    size_t offset;
    float lo,hi,step;
    const char *unit;
    const char *const *choices;
} Spec;
#define KNOB(n,field,lo,hi,step,unit) {n,offsetof(Sound,field),lo,hi,step,unit,NULL}
#define MODE(n,options) {n,0,0,sizeof(options)/sizeof(*options)-1,1,"",options}
#define DEPTH(n,field) KNOB(n,field,0,1,.025f,"%")
#define TIME(n,field) KNOB(n,field,0,10,.05f,"S")
static const Spec specs[PARAMS]={
    MODE("WAVE",waves1), MODE("SCALE",feet1), DEPTH("WIDTH",width), DEPTH("LEVEL",mix1),
    MODE("WAVE",waves2), MODE("SCALE",feet2), KNOB("PITCH",interval,-12,12,1,"ST"), DEPTH("LEVEL",mix2),
    KNOB("TUNE",cents,-100,100,5,"CT"), TIME("GLIDE",glide), DEPTH("MG/T",pitch_mg), DEPTH("EG1/EXT",pitch_eg),
    DEPTH("HP MG",hp_mg), DEPTH("HP EG2",hp_eg), DEPTH("LP MG",lp_mg), DEPTH("LP EG2",lp_eg),
    TIME("DELAY",delay), TIME("ATTACK",attack1), TIME("RELEASE",release1), KNOB("HOLD 2",hold,0,20,.1f,"S"),
    TIME("ATTACK",attack2), TIME("DECAY",decay), DEPTH("SUSTAIN",sustain), TIME("RELEASE",release2),
    KNOB("MG RATE",mg_hz,.1f,20,.1f,"HZ"), DEPTH("SHAPE",shape), KNOB("AMP",gain,0,32,.25f,"X"), DEPTH("THRESH",threshold),
    KNOB("LOW CUT",low_cut,50,2500,25,"HZ"), KNOB("HIGH CUT",high_cut,100,5000,50,"HZ"),
    KNOB("CV ADJ",cv_adjust,.5f,2,.05f,"X"), MODE("FILTER",models),
    KNOB("HPF",filters.hp_hz,50,15000,1,"HZ"), DEPTH("PEAK",filters.hp_peak),
    KNOB("LPF",filters.lp_hz,50,15000,1,"HZ"), DEPTH("PEAK",filters.lp_peak)
};

float control_get(const Sound *s,int id)
{
    if ((unsigned)id>=PARAMS) return 0;
    switch (id) {
    case WAVE1: return s->wave1;
    case RANGE1: return s->range1;
    case WAVE2: return s->wave2;
    case RANGE2: return s->range2;
    case MODEL: return s->filters.model;
    default: return *(const float *)((const unsigned char *)s+specs[id].offset);
    }
}

bool control_set(Sound *s,int id,float value)
{
    if ((unsigned)id>=PARAMS || !isfinite(value)) return false;
    const Spec *p=&specs[id];
    if (value<p->lo || value>p->hi || (p->choices && value!=floorf(value))) return false;
    switch (id) {
    case WAVE1: s->wave1=(int)value; break;
    case RANGE1: s->range1=(int)value; break;
    case WAVE2: s->wave2=(int)value; break;
    case RANGE2: s->range2=(int)value; break;
    case MODEL: s->filters.model=(PanelModel)(int)value; break;
    default: *(float *)((unsigned char *)s+p->offset)=value; break;
    }
    return true;
}

/* Service §7-4: dial 5 = 500 Hz. Interpolate log2(Hz/50) smoothly
   through 0, 5 and 10; invert the quadratic without cancellation. */
static const float taper=3.16992500144f, slope=5.05889368905f;

float cutoff_position(float hz)
{
    if (hz<=50) return 0;
    if (hz>=15000) return 1;
    if (hz==500) return .5f;
    float oct=logf(hz/50)*1.442695041f;
    return 2*oct/(slope+sqrtf(slope*slope+4*taper*oct));
}

/* A profile stores values in Sound units at the eleven numbered positions.
   Both directions use the same monotone segments. No audio-thread fitting. */
typedef struct { int model,id; float y[11]; } Pot;
static const Pot measured[]={
#include <pot_samples.h>
    {-1,-1,{0}}
};

static const float *samples(int model,int id)
{
    for (const Pot *p=measured;p->id>=0;++p)
        if (p->model==model && p->id==id) return p->y;
    return NULL;
}

float control_position(int model,int id,float value)
{
    if ((unsigned)id>=PARAMS || !isfinite(value)) return 0;
    const Spec *p=&specs[id];
    if (value<=p->lo) return 0;
    if (value>=p->hi) return 1;
    const float *y=samples(model,id);
    if (y) {
        int i=0;
        while (i<9 && value>y[i+1]) ++i;
        float u=id==HP_FREQ || id==LP_FREQ ? logf(value/y[i])/logf(y[i+1]/y[i]) :
                                             (value-y[i])/(y[i+1]-y[i]);
        return .1f*(i+u);
    }
    if (id==HP_FREQ || id==LP_FREQ) return cutoff_position(value);
    /* Approximate an audio-taper mixer (15% at noon) with a rational law. */
    if (id==MIX1 || id==MIX2) return 17*value/(3+14*value);
    return (value-p->lo)/(p->hi-p->lo);
}

bool control_travel(Sound *s,int id,float x)
{
    if (!s || (unsigned)id>=PARAMS || !(x>=0 && x<=1)) return false;
    const Spec *p=&specs[id];
    if (x==0 || x==1) return control_set(s,id,x==0?p->lo:p->hi);
    const float *y=samples(s->filters.model,id);
    float value=p->lo+x*(p->hi-p->lo);
    if (y) {
        float u=10*x;
        int i=u>=10?9:(int)u;
        value=id==HP_FREQ || id==LP_FREQ ? y[i]*exp2f((u-i)*logf(y[i+1]/y[i])*1.442695041f) :
                                           y[i]+(u-i)*(y[i+1]-y[i]);
    } else if (p->choices) value=floorf(value+.5f);
    else if (id==HP_FREQ || id==LP_FREQ) value=x==.5f?500.f:50.f*exp2f(x*(slope+taper*x));
    else if (id==MIX1 || id==MIX2) value=3*x/(17-14*x);
    return control_set(s,id,fminf(p->hi,fmaxf(p->lo,value)));
}

bool control_cc(Sound *s,int id,unsigned value)
{
    if ((unsigned)id>=PARAMS || value>127) return false;
    bool centered=id==HP_FREQ || id==LP_FREQ || id==MIX1 || id==MIX2 || id==INTERVAL || id==CENTS ||
                  id==WIDTH || id==LP_PEAK || id==HP_PEAK;
    return control_travel(s,id,!centered?value/127.f:value<=64?value/128.f:.5f+(value-64)/126.f);
}

void control_edit(Sound *s,int id,int delta,bool fine)
{
    if ((unsigned)id>=PARAMS) return;
    const Spec *p=&specs[id];
    float d=p->step;
    if (!p->choices && fine) d=p->unit[0]=='S'?(p->unit[1]?.01f:.001f):d*.1f;
    control_set(s,id,fminf(p->hi,fmaxf(p->lo,control_get(s,id)+delta*d)));
}

bool control_turn(Sound *s,int id,int delta,bool fine,bool travel)
{
    if (!s || !delta || (unsigned)id>=PARAMS) return false;
    float old=control_get(s,id);
    if (travel && !specs[id].choices) {
        float x=control_position(s->filters.model,id,old)+delta*(fine?.001f:.01f);
        /* Remove cumulative inverse-map roundoff at the marked stops. */
        float nearest=roundf(x*10)*.1f;
        if (fabsf(x-nearest)<.00001f) x=nearest;
        control_travel(s,id,fminf(1,fmaxf(0,x)));
        if (id>=HP_FREQ) s->filters.focus=id-HP_FREQ+1;
    } else if (id>=HP_FREQ) panel_turn(&s->filters,id-HP_FREQ+1,delta,fine);
    else control_edit(s,id,delta,fine);
    return old!=control_get(s,id);
}

void control_readout(const Sound *s,int id,PanelKnob *k)
{
    if ((unsigned)id>=PARAMS) return;
    const Spec *p=&specs[id];
    float x=control_get(s,id);
    k->position=control_position(s->filters.model,id,x);
    k->name=p->name;
    if (p->choices) snprintf(k->value,sizeof k->value,"%s",p->choices[(int)x]);
    else if (p->unit[0]=='%') snprintf(k->value,sizeof k->value,"%.1f%%",100*x);
    else if (p->unit[0]=='S' && !p->unit[1]) snprintf(k->value,sizeof k->value,"%.0f MS",x*1000);
    else if (p->hi>=100) snprintf(k->value,sizeof k->value,"%.0f %s",x,p->unit);
    else snprintf(k->value,sizeof k->value,"%.2f %s",x,p->unit);
}
