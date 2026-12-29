#include "voice.h"
#include <math.h>
#include <string.h>

/* Use the entire 0..8 V tap without clipping the last three keys. The service
   manual specifies octave ratios; 1 V on the lowest C is our normalization. */
static const float hz_per_volt=130.81278265f;

static float limit(float x,float low,float high)
{
    return x<low?low:x>high?high:x;
}

Sound initial_sound(void)
{
    return (Sound){.filters={65,.15f,2100,.48f,PANEL_LOADED,0},
        .wave1=1,.range1=2,.range2=0,.wave2=1,.interval=.055f,
        .mix1=.72f,.mix2=.35f,.lp_eg=.28f,.attack1=.05f,.release1=.1f,
        .attack2=.005f,.decay=.28f,.sustain=.64f,.release2=.15f,
        .shape=.5f,.mg_hz=4,.gain=2,.low_cut=70,.high_cut=1600,
        .threshold=.08f,.cv_adjust=1};
}

void voice_init(Voice *v,float rate,uint32_t seed)
{
    *v=(Voice){.sound=initial_sound(),.rate=rate,.seed=seed?seed:1,
               .key_hz=220,.target_hz=220,.phase2=1589137900u};
    v->volts[KEY_GATE]=v->volts[SWITCH]=v->volts[DETECT]=5;
    v->volts[PULSE]=5; /* Phase zero is high, including the first cable read. */
    v->volts[KEY_CV]=220/hz_per_volt;
    v->color.seed=(seed^0x45d9f3bu)|1u;
}

void voice_rack(Voice *v,unsigned id)
{
    if (id>=RACK_COUNT || id==v->rack.id) return;
    memset(&v->rack,0,sizeof v->rack);
    v->rack.id=id;
    v->volts[MOD_OUT]=0;
    v->fade[MOD_IN]=v->fade[MOD_GAIN]=0;
}

bool voice_patch(Voice *v,Patch p)
{
    if (!patch_valid(&p)) return false;
    for (int i=1;i<KEY_CV;++i)
        if (p.from[i]!=v->sound.cables.from[i] && jack[i].kind!=CONTACT)
            v->fade[i]=96;
    v->sound.cables=p;
    return true;
}

void voice_note(Voice *v,int note)
{
    v->gate=note>=0 && note<128;
    if (v->gate) v->target_hz=440*exp2f((note-69)/12.f);
}

/* Every cable reads the preceding sample. Preserve the edge timing of gates;
   ramp out only the discontinuity caused by changing an analog connection. */
static float read_in(Voice *v,int j,float normal)
{
    int source=v->sound.cables.from[j];
    float x=source?limit(v->volts[source],jack[j].min,jack[j].max):normal;
    if (v->fade[j]) {
        if (v->fade[j]==96) v->offset[j]=v->input[j]-x;
        x+=v->offset[j]*(v->fade[j]--/96.f);
        x=limit(x,jack[j].min,jack[j].max);
    }
    return v->input[j]=x;
}

/* Carry the part of a small step lost to binary32 rounding into the next
   sample. Keep the subtraction order: reassociation would erase the carry. */
static float accumulate(float value,float step,float *carry)
{
    float delta=step+*carry;
    float next=value+delta;
    *carry=delta-(next-value);
    return next;
}

/* DAR uses delay before attack. EG2 continues its current stage during
   the extra gate interval after release. Retriggers start at current level. */
static float contour(Envelope *e,bool gate,float rate,float delay,float hold,
                     float attack,float decay,float sustain,float release)
{
    enum { IDLE, WAIT, RISE, FALL, LEVEL, TAIL };
    if (gate && !e->gate) {
        e->stage=WAIT;
        e->wait=(unsigned)(rate*delay+.5f);
    }
    if (!gate && e->gate) e->wait=(unsigned)(rate*hold+.5f);
    e->gate=gate;
    if (!gate) {
        if (e->wait) --e->wait;
        else if (e->stage!=IDLE) e->stage=TAIL;
    }
    if (e->stage==WAIT) {
        if (e->wait) { --e->wait; return e->value; }
        e->stage=RISE;
    }
    if (e->stage==RISE) {
        e->value+=attack>0?1/(attack*rate):1;
        if (e->value>=1) { e->value=1; e->decay_carry=0; e->stage=FALL; }
    } else if (e->stage==FALL) {
        float samples=decay*rate;
        e->value=samples>1?accumulate(e->value,(sustain-1)/samples,&e->decay_carry):sustain;
        if (e->value<=sustain) { e->value=sustain; e->stage=LEVEL; }
    } else if (e->stage==LEVEL) e->value=sustain;
    else if (e->stage==TAIL) {
        e->value-=release>0?1/(release*rate):1;
        if (e->value<=0) { e->value=0; e->stage=IDLE; }
    }
    return e->value;
}

static float random_bipolar(Voice *v)
{
    uint32_t x=v->seed;
    x^=x<<13; x^=x>>17; x^=x<<5;
    v->seed=x;
    return (x>>8)*(1.f/8388608)-1;
}

/* Quadratic integrated edge correction at a saw reset. */
float saw(float phase,float step)
{
    float s=(float)(2*phase-1);
    if (phase<step) { float d=1-(float)phase/step; return s+d*d; }
    if (phase>1-step && step>0) { float d=1-(float)(1-phase)/step; return s-d*d; }
    return s;
}

static float pulse(float phase,float step,float duty)
{
    float other=phase-duty;
    return duty>0?saw(other+(other<0),step)-saw(phase,step)+2*duty-1:0;
}

/* Twice the tail of a symmetric, unit-area smoothing kernel. The small
   negative outer lobe keeps the fundamental at high notes. */
static float edge_tail(float x)
{
    if (x<1) return 1+x*(-1.84f+x*(.44f+.32f*x));
    float z=2-x;
    return -.08f*z*z*(3-2*z);
}

/* Merge the two switch trains before smoothing. Each edge reverses the
   product. Simultaneous edges therefore cancel, including at the centre.
   A two-sample half-window spans <1 cycle per oscillator, at most 4 edges. */
static float switches(float a,float b,float next_a,float next_b,float dp,float dq)
{
    if (a>=2*dp && b>=2*dq) return 0;
    float ta=a<2*dp?a/dp:2, tb=b<2*dq?b/dq:2;
    float sum=0;
    for (int i=0;i<4 && (ta<2 || tb<2);++i) {
        float x;
        if (ta<tb) {
            x=ta;
            a+=next_a; next_a=1-next_a;
            ta=a<2*dp?a/dp:2;
        } else {
            x=tb;
            b+=next_b; next_b=1-next_b;
            tb=b<2*dq?b/dq:2;
        }
        sum+=(i&1)?-edge_tail(x):edge_tail(x);
    }
    return sum;
}

float ring_tap(float p,float q,float dp,float dq,float duty)
{
    bool a=p<duty, b=q<.5f;
    float past=switches(a?p:p-duty,b?q:q-.5f,a?1-duty:duty,.5f,dp,dq);
    float future=switches(a?duty-p:1-p,b?.5f-q:1-q,a?1-duty:duty,.5f,dp,dq);
    float out=(a==b?-1.f:1.f)*(1-past-future);
    /* Match the solo square's edge kernel over the last 1% of WIDTH. */
    if (duty<.005f) {
        float square=pulse(q,dq,.5f);
        out=square+(200*duty)*(out-square);
    }
    return out;
}

static uint32_t advance(uint32_t p,float delta)
{
    return p+(uint32_t)(delta*4294967296.f+.5f);
}

static float drift_random(AnalogState *a)
{
    uint32_t x=a->seed;
    x^=x<<13; x^=x>>17; x^=x<<5;
    a->seed=x;
    return (x>>8)*0x1p-23f-1;
}

static float approach(float x,float target,float step)
{
    return x<target-step?x+step:x>target+step?x-step:target;
}

/* Independent smoothed pitch wander plus a shared supply/temperature term.
   No per-note restart and no dependence on the audio-noise generator. */
static void analog_tick(Voice *v,float *a,float *b)
{
    AnalogState *c=&v->color;
    if (!v->analog.character && !v->analog.drive && !v->analog.drift &&
        !c->character && !c->drive && !c->drift) { c->width=v->sound.width; return; }
    float step=100/v->rate;
    c->character=approach(c->character,limit(v->analog.character*.01f,0,1),step);
    c->drive=approach(c->drive,limit(v->analog.drive*.01f,0,1),step);
    c->drift=approach(c->drift,limit(v->analog.drift*.01f,0,1),step);
    if (!v->count || !c->character) c->width=v->sound.width;
    else c->width=approach(c->width,v->sound.width,2*step);
    if (c->drift==0) return;
    if (c->phase>=1 || (!c->phase && !c->to[0] && !c->to[1])) {
        if (c->phase>=1) c->phase-=1;
        float common=.45f*drift_random(c);
        for (int i=0;i<2;++i) {
            c->from[i]=c->to[i];
            c->to[i]=(common+1.35f*drift_random(c))*(1.f/1200);
        }
    }
    float x=c->phase*c->phase*(3-2*c->phase);
    *a+=c->drift*(c->from[0]+x*(c->to[0]-c->from[0]));
    *b+=c->drift*(c->from[1]+x*(c->to[1]-c->from[1]));
    c->phase+=1.25f/v->rate;
}

/* A bowed ramp adds even harmonics without changing the reset step.
   The correction has zero integral and equal values at the two ends. */
static float ramp_bow(float phase)
{
    return phase*(1-phase)-1.f/6;
}

float voice_sample(Voice *v,float wheel,bool pressed,float external)
{
    const Sound *s=&v->sound;
    const PanelFilter *f=&s->filters;
    float r=v->rate,*o=v->volts;
    wheel=isfinite(wheel)?limit(wheel,-5,5):0;
    external=isfinite(external)?limit(external,-1,1):0;
    float glide_samples=s->glide*r;
    if (glide_samples<=4 || v->key_hz==v->target_hz) {
        v->key_hz=v->target_hz;
        v->glide_carry=0;
    } else {
        float step=(v->target_hz-v->key_hz)*(5/(1+glide_samples));
        v->key_hz=accumulate(v->key_hz,step,&v->glide_carry);
    }
    float key=v->key_hz/hz_per_volt;
    float hz=read_in(v,BOTH_HZ,key),hz2=read_in(v,TWO_HZ,hz);
    float g=read_in(v,TRIG,v->gate?0:5);
    bool g1=read_in(v,TRIG1,g)<=.1f;
    float a=contour(&v->a,g1,r,s->delay,0,s->attack1,0,1,s->release1);
    float b=contour(&v->b,g<=.1f,r,0,s->hold,s->attack2,s->decay,s->sustain,s->release2);
    float skew=limit(1-s->shape,.001f,.999f), t=v->mg*0x1p-32f;
    float tri=5*(t<skew?t/skew:(1-t)/(1-skew))-2.5f;
    float total=read_in(v,TOTAL,tri), local=read_in(v,FREQ,5*(a-1));
    float hp=read_in(v,HP_CV,5*(b-s->sustain));
    float lp=read_in(v,LP_CV,5*(b-s->sustain));
    float gain=limit(b+.2f*read_in(v,INITIAL,0),0,1);
    bool clock=read_in(v,CLOCK_IN,5)<=.1f;
    float sample=read_in(v,SAMPLE_IN,0);
    unsigned rack=v->rack.id;
    float mod=0,signal=0,control=0;
    if (rack) {
        const RackSpec *spec=&racks[rack];
        /* Patch inputs sample old outputs before this tick publishes new ones.
           The internal oscillator feed is filled in below, after synthesis. */
        if (spec->normal_signal || s->cables.from[MOD_IN])
            signal=read_in(v,MOD_IN,o[spec->normal_signal]);
        control=read_in(v,MOD_GAIN,o[spec->normal_control]);
    } else mod=read_in(v,MOD_IN,0)*(.2f*read_in(v,MOD_GAIN,5*a));
    float ext=read_in(v,AUDIO_IN,0);
    float esp=read_in(v,ESP_IN,external);
    /* No further cable reads below this point. */
    if (clock && !v->clock) o[HOLD]=sample;
    v->clock=clock;
    o[KEY_CV]=limit(key,0,8); o[KEY_GATE]=v->gate?0:5;
    o[SWITCH]=pressed?0:5; o[WHEEL]=wheel;
    o[EG1]=5*(a-1); o[INV1]=-o[EG1]; o[INV2]=5*(1-b);
    o[RAMP]=tri; o[PULSE]=t<skew?5:0;
    v->mg=advance(v->mg,s->mg_hz/r);
    o[MOD_OUT]=mod;
    o[WHITE]=2.5f*random_bipolar(v);
    /* Voss-style octaves: replace at most one random row per sample. */
    float drift1=0,drift2=0;
    analog_tick(v,&drift1,&drift2);
    unsigned n=++v->count, row=0;
    while (row<12 && !(n&1)) { ++row; n>>=1; }
    if (row<12) {
        int32_t fresh=(int32_t)(random_bipolar(v)*8388608.f);
        v->pink_sum+=fresh-v->pink[row];
        v->pink[row]=fresh;
    }
    o[PINK]=limit((v->pink_sum*0x1p-23f+random_bipolar(v))*.38f,-2.5f,2.5f);
    am_esp(&v->esp,esp,r,s->gain,s->low_cut,s->high_cut,s->threshold);
    o[AMP]=v->esp.amp; o[BAND]=v->esp.band;
    float pitch=v->esp.pitch_hz;
    if (v->stable_pitch && pitch>0 && v->tracked_hz>0)
        pitch=v->tracked_hz+(pitch-v->tracked_hz)*(32.f/r);
    v->tracked_hz=pitch;
    o[PITCH]=limit(pitch*s->cv_adjust/hz_per_volt,0,8.4f);
    o[FOLLOW]=v->esp.env; o[DETECT]=v->esp.gate?0:5;

    float tune=s->cents/1200+s->pitch_mg*total+s->pitch_eg*local;
    v->freq1=limit(hz_per_volt*hz*exp2f(tune+s->range1-2+drift1),0,.45f*r);
    v->freq2=limit(hz_per_volt*hz2*exp2f(tune+s->range2-1+s->interval/12+drift2),0,.45f*r);
    float d1=v->freq1/r,d2=v->freq2/r;
    float p=v->phase1*0x1p-32f,q=v->phase2*0x1p-32f;
    float color=v->color.character;
    float width=s->width+color*(v->color.width-s->width);
    /* A curved charging ramp moves the threshold crossing; both the mixer
       and the switching modulator see this edge. Preserve both end stops. */
    width+=.12f*color*width*(1-width);
    float duty=.5f*(1-width);
    float one;
    if (!s->wave1 && !color) one=1-4*fabsf(p-.5f);
    else if (!s->wave1) {
        float tip=.5f+.027f*color;
        one=1-2*fabsf(p-tip)/(p<tip?tip:1-tip);
    } else if (s->wave1==1) one=saw(p,d1)+.32f*color*ramp_bow(p);
    else if (s->wave1==2) {
        one=pulse(p,d1,duty);
        /* Remove the duty-dependent bias in the audio path only. */
        if (duty>0) one+=color*width;
    } else one=random_bipolar(v);
    /* At zero duty the audio pulse is muted but the bipolar switching
       tap stays low (-1), so the inverted product passes VCO2. */
    float two=s->wave2==0?saw(q,d2)+.23f*color*ramp_bow(q):s->wave2==3 && duty>0?ring_tap(p,q,d1,d2,duty):
              pulse(q,d2,s->wave2==2?.125f:.5f);
    if (s->wave2==2) two+=color*.75f;
    v->phase1=advance(v->phase1,d1); v->phase2=advance(v->phase2,d2);
    float mixed=.5f*(one*s->mix1+two*s->mix2)+ext/1.5f;
    if (rack) {
        if (!racks[rack].normal_signal && !s->cables.from[MOD_IN])
            signal=read_in(v,MOD_IN,2.5f*two);
        RackFrame frame={p,d1,one,limit(signal*.4f,-1,1),control*.2f,width,r};
        /* Retain the selected excitation waveform on phase-driven racks too. */
        float tap=.86f*rack_sample(&v->rack,&frame)+.14f*limit(one,-1,1);
        o[MOD_OUT]=2.5f*tap;
        /* The expansion replaces the first oscillator bus, leaving a separate
           dry second oscillator and the external return available for mixing. */
        mixed=.5f*(tap*s->mix1+two*s->mix2)+ext/1.5f;
    }
    float high=f->hp_hz*exp2f(2*(total*s->hp_mg+hp*s->hp_eg));
    float low=f->lp_hz*exp2f(2*(total*s->lp_mg+lp*s->lp_eg));
    float x;
    enum RackPath path=rack_path(rack);
    if (path==PARALLEL_BANDS) {
        /* Parallel high and low bands retain the middle when cutoffs cross. */
        float upper=am_filter_driven(&v->hp,mixed,high,f->hp_peak,r,1,f->model,v->color.drive);
        float lower=am_filter_driven(&v->lp,mixed,low,f->lp_peak,r,0,f->model,v->color.drive);
        x=.55f*(upper+lower)*gain;
    } else if (path==LP_TO_HP) {
        /* Damping before the high-pass resonator. */
        x=am_filter_driven(&v->lp,mixed,low,f->lp_peak,r,0,f->model,v->color.drive);
        x=am_filter_driven(&v->hp,x,high,f->hp_peak,r,1,f->model,v->color.drive)*gain;
    } else {
        x=am_filter_driven(&v->hp,mixed,high,f->hp_peak,r,1,f->model,v->color.drive);
        x=am_filter_driven(&v->lp,x,low,f->lp_peak,r,0,f->model,v->color.drive)*gain;
    }
    v->dc=x-v->last+.9993f*v->dc;
    v->last=x;
    if (fabsf(v->dc)<1e-20f) v->dc=0;
    o[AUDIO_OUT]=v->dc/(1+fabsf(v->dc));
    return .65f*o[AUDIO_OUT];
}
