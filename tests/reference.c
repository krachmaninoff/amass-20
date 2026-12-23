#include "controls.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

#ifdef NDEBUG
#error Reference tests require assertions
#endif

static const float rate=24000000.f/544;
static const double c3=130.8127826503;

/* A3, either oscillator at 8', flat peaks, no contour on the filters. */
static Voice start(void)
{
    Voice v;
    voice_init(&v,rate,1978);
    Sound *s=&v.sound;
    s->filters=(PanelFilter){50,0,15000,0,PANEL_LOADED,0};
    s->wave1=0; s->range2=1; s->interval=0;
    s->mix1=.5f; s->mix2=0;
    s->attack1=s->attack2=s->release1=s->release2=s->decay=0;
    s->sustain=1; s->lp_eg=0;
    voice_note(&v,57);
    return v;
}

static void plug(Voice *v,int input,int source)
{
    Patch p=v->sound.cables;
    assert(patch_set(&p,input,source,true));
    assert(voice_patch(v,p));
}

static double tick(Voice *v,float wheel,bool pressed,float ext)
{
    double x=voice_sample(v,wheel,pressed,ext);
    assert(isfinite(x) && fabs(x)<=.65);
    return x;
}

static double rms(Voice *v,int n,float wheel,bool pressed)
{
    double sum=0;
    for (int i=0;i<n;++i) {
        double x=tick(v,wheel,pressed,0);
        sum+=x*x;
    }
    return sqrt(sum/n);
}

/* Measure sounding pitch, including the filter pair and VCA. Check each
   period too: averaging over a whole MG cycle could miss leaking vibrato. */
static double worst_cents;
static void expect_tone(Voice *v,float wheel,double hz)
{
    rms(v,16384,wheel,false);
    double prev=0,last=0,first=0,sum=0;
    int up=0;
    for (int i=0;i<12288;++i) {
        double x=tick(v,wheel,false,0);
        sum+=x*x;
        if (prev<0 && x>=0) {
            double edge=i-x/(x-prev);
            if (!up) first=edge;
            else assert(fabs((edge-last)*hz/rate-1)<.01);
            last=edge;
            ++up;
        }
        prev=x;
    }
    assert(up>10 && sqrt(sum/12288)>.01);
    double cents=1200*log2((up-1)*(double)rate/(last-first)/hz);
    worst_cents=fmax(worst_cents,fabs(cents));
    assert(fabs(cents)<3);
}

static void pitch(void)
{
    for (int second=0;second<2;++second) {
        Voice v=start();
        v.sound.mix1=second?0:.5f; v.sound.mix2=second?.5f:0;
        voice_note(&v,84);
        plug(&v,BOTH_HZ,WHEEL);
        for (int volts=1;volts<=4;volts*=2) {
            expect_tone(&v,volts,c3*volts);
            assert(fabs(v.volts[KEY_CV]-8)<.00001 && v.volts[KEY_GATE]==0);
        }
        plug(&v,TWO_HZ,KEY_CV);
        expect_tone(&v,3,second?8*c3:3*c3);
        voice_note(&v,57);
        expect_tone(&v,3,second?220:3*c3);
        plug(&v,TWO_HZ,NORMAL);
        expect_tone(&v,3,3*c3);
        plug(&v,BOTH_HZ,NORMAL);
        expect_tone(&v,3,220);

        /* Hold EG1 inactive (normal -5 V); TOTAL remains an independent
           +1 octave via the A3 keyboard tap even when FREQ takes zero. */
        plug(&v,TRIG1,SWITCH);
        plug(&v,TOTAL,KEY_CV);
        v.sound.pitch_mg=c3/220; v.sound.pitch_eg=.2f;
        expect_tone(&v,0,220);
        plug(&v,FREQ,WHEEL);
        v.sound.pitch_eg=1;
        expect_tone(&v,-1,220);
        expect_tone(&v,0,440);
        expect_tone(&v,1,880);
        v.sound.pitch_eg=0;
        expect_tone(&v,1,440);
        v.sound.pitch_eg=.2f;
        plug(&v,FREQ,NORMAL);
        expect_tone(&v,1,220);
    }
}

static void triggers(void)
{
    Voice v=start();
    plug(&v,TRIG,SWITCH);
    assert(rms(&v,4096,0,false)==0 && !v.a.gate && !v.b.gate);
    assert(v.volts[KEY_GATE]==0);
    voice_note(&v,-1);
    assert(rms(&v,4096,0,true)>.03 && v.a.gate && v.b.gate);
    assert(v.volts[KEY_GATE]==5);
    plug(&v,TRIG1,KEY_GATE);
    assert(rms(&v,4096,0,true)>.03 && !v.a.value && v.b.value==1);
    voice_note(&v,69);
    rms(&v,16384,0,false);
    assert(v.a.value==1 && !v.b.value && rms(&v,4096,0,false)<1e-5);
    plug(&v,TRIG1,NORMAL);
    tick(&v,0,false,0);
    assert(!v.a.gate && !v.b.gate);
    plug(&v,TRIG,NORMAL);
    assert(rms(&v,4096,0,false)>.03 && v.a.gate && v.b.gate);

    /* A pitch change on an uninterrupted gate vs a real re-attack. */
    v.sound.sustain=.25f; v.sound.release2=.1f;
    rms(&v,128,0,false);
    voice_note(&v,57);
    tick(&v,0,false,0);
    assert(v.freq1==220 && v.b.value==.25f);
    voice_note(&v,-1);
    rms(&v,256,0,false);
    float tail=v.b.value;
    assert(tail>0 && tail<.25f);
    v.sound.attack2=.1f;
    voice_note(&v,57);
    tick(&v,0,false,0);
    assert(v.b.value>tail && v.b.value<tail+.001f);
}

/* Characterize this model's closure latch with a changing input during
   the low interval. An active-low tracker would release at 2 V instead. */
static void sample_hold(void)
{
    Voice v=start();
    plug(&v,SAMPLE_IN,WHEEL);
    plug(&v,CLOCK_IN,SWITCH);
    plug(&v,BOTH_HZ,HOLD);
    rms(&v,256,1,false);
    rms(&v,128,1,true);
    rms(&v,512,2,true);
    expect_tone(&v,2,c3);
    rms(&v,128,2,true);
    expect_tone(&v,1,2*c3);
}

/* Use one self-oscillating filter as an audible cutoff probe. Key up:
   EG2 filter normal = -2.5 V; released switch opens the main VCA. */
static void cutoff(int model,int local)
{
    Voice v=start();
    bool hp=local==HP_CV;
    voice_note(&v,-1);
    v.sound.mix1=0; v.sound.sustain=.5f;
    assert(control_set(&v.sound,MODEL,model));
    assert(control_set(&v.sound,hp?HP_FREQ:LP_FREQ,660));
    assert(control_set(&v.sound,hp?HP_PEAK:LP_PEAK,1));
    int depth=hp?HP_EG:LP_EG, common=hp?HP_MG:LP_MG;
    assert(control_set(&v.sound,depth,.2f));
    plug(&v,INITIAL,SWITCH);
    plug(&v,hp?LP_CV:HP_CV,WHEEL);
    expect_tone(&v,.5f,330);
    plug(&v,local,WHEEL);
    assert(control_set(&v.sound,depth,1));
    expect_tone(&v,-.5f,330);
    expect_tone(&v,0,660);
    expect_tone(&v,.5f,1320);
    assert(control_set(&v.sound,common,c3/440));
    plug(&v,TOTAL,KEY_CV); /* A3 tap scaled for +1 octave */
    expect_tone(&v,-.5f,660);
    assert(control_set(&v.sound,depth,0));
    expect_tone(&v,-.5f,1320);
    assert(control_set(&v.sound,depth,.2f));
    plug(&v,local,NORMAL);
    expect_tone(&v,.5f,660);
    plug(&v,TOTAL,WHEEL);
    expect_tone(&v,0,330);
    plug(&v,TOTAL,NORMAL);
    /* Restored MG should sweep well above and below the stationary note. */
    rms(&v,4096,0,false);
    int shortest=1000,longest=0,last=-1;
    double prev=0;
    for (int i=0;i<12000;++i) {
        double x=tick(&v,0,false,0);
        if (prev<0 && x>=0) {
            if (last>=0) {
                if (i-last<shortest) shortest=i-last;
                if (i-last>longest) longest=i-last;
            }
            last=i;
        }
        prev=x;
    }
    assert(shortest<90 && longest>200);
}

static void gain(void)
{
    Voice v=start();
    v.sound.sustain=.4f;
    plug(&v,INITIAL,WHEEL);
    const float cv[]={-5,0,3,5};
    double level[4];
    for (int i=0;i<4;++i) {
        Voice copy=v;
        rms(&copy,8192,cv[i],false);
        level[i]=rms(&copy,8192,cv[i],false);
    }
    assert(level[0]>.01 && fabs(level[0]-level[1])<1e-6);
    assert(level[2]>2*level[1] && fabs(level[2]-level[3])<1e-5);
    printf("EG2 2 V + initial -5/0/3/5 V RMS %.4f %.4f %.4f %.4f\n",
           level[0],level[1],level[2],level[3]);

    /* MVCA: signed signal through EG1, then wheel replaces EG1. */
    v=start();
    plug(&v,MOD_IN,EG1);
    plug(&v,TRIG1,SWITCH);
    plug(&v,TOTAL,MOD_OUT);
    v.sound.pitch_mg=.2f;
    expect_tone(&v,5,220); /* -5 V signal, EG1 closed */
    plug(&v,MOD_GAIN,WHEEL);
    expect_tone(&v,-5,220);
    expect_tone(&v,5,110);
    plug(&v,MOD_GAIN,NORMAL);
    expect_tone(&v,5,220);
    plug(&v,MOD_IN,KEY_CV);
    plug(&v,TRIG1,NORMAL);
    v.sound.pitch_mg=c3/220;
    expect_tone(&v,0,440);
}

/* Tag three inputs at once. Cable pulls must remove just the injected
   line, and both filters must be able to reject that line. */
static void mixer(void)
{
    Voice v=start();
    v.sound.interval=7; v.sound.mix2=.25f;
    const double hz[]={220,220*exp2(7./12),997};
    const double tau=6.283185307179586;
    for (int pass=0;pass<5;++pass) {
        if (pass==1) plug(&v,AUDIO_IN,AMP);
        if (pass==4) plug(&v,AUDIO_IN,NORMAL);
        v.sound.filters.hp_hz=pass==2?15000:50;
        v.sound.filters.lp_hz=pass==3?50:15000;
        double re[3]={0},im[3]={0};
        enum { N=16384 };
        for (int i=-4096;i<N;++i) {
            double x=tick(&v,0,false,.12f*sin(tau*i*hz[2]/rate));
            if (i<0) continue;
            for (int k=0;k<3;++k) {
                double phase=tau*i*hz[k]/rate;
                re[k]+=x*cos(phase); im[k]+=x*sin(phase);
            }
        }
        double ext=2*hypot(re[2],im[2])/N;
        if (pass==1) printf("EXT 997 Hz amplitude %.4f\n",ext);
        if (pass==2 || pass==3) assert(ext<.015);
        else {
            assert(2*hypot(re[0],im[0])/N>.04 && 2*hypot(re[1],im[1])/N>.04);
            assert(pass==1?ext>.05:ext<.003);
        }
    }
}

/* The VCO1 width knob should color ring even with triangle selected and
   its mixer level at zero. Look for VCO2 carrier bleed as duty narrows. */
static void ring_width(void)
{
    Voice v=start();
    /* Avoid a fifth: 3*f1-f2 would be within 1 Hz of f2. */
    v.sound.wave2=3; v.sound.interval=6;
    const double f2=220*sqrt(2.);
    v.sound.mix1=0; v.sound.mix2=.5f;
    const float widths[]={0,.25f,.5f,.75f,.99f,1};
    double previous=-1;
    for (unsigned pass=0;pass<sizeof widths/sizeof *widths;++pass) {
        v.sound.width=widths[pass];
        rms(&v,8192,0,false);
        double re=0,im=0,sum=0;
        for (int i=0;i<16384;++i) {
            double x=tick(&v,0,false,0);
            double phase=6.283185307179586*i*f2/rate;
            re+=x*cos(phase); im+=x*sin(phase); sum+=x*x;
        }
        double carrier=2*hypot(re,im)/16384;
        printf("Ring width %.2f carrier %.4f RMS %.4f\n",widths[pass],carrier,sqrt(sum/16384));
        assert(sqrt(sum/16384)>.04);
        assert(pass ? carrier>previous-.003 : carrier<.01);
        if (pass==2) assert(carrier>.04);
        previous=carrier;
    }
    /* A constant low logic input leaves a carrier even though an isolated
       zero-duty audio pulse is silent. Compare with matched phase/state. */
    for (int wave=0;wave<4;++wave) {
        Voice ring=start();
        ring.sound.wave1=wave; ring.sound.wave2=3; ring.sound.interval=6;
        ring.sound.mix1=0; ring.sound.mix2=.5f; ring.sound.width=1;
        Voice square=ring;
        square.sound.wave2=1;
        for (int i=0;i<4096;++i) {
            double x=tick(&ring,0,false,0), y=tick(&square,0,false,0);
            assert(fabs(x-y)<1e-6);
        }
    }
    Voice solo=start();
    solo.sound.wave1=2; solo.sound.width=1;
    assert(rms(&solo,4096,0,false)<1e-6);
}

/* A silent key and a long hold expose even a one-sample false trigger.
   Both gate consumers must react one cable sample after the first low. */
static bool startup(void)
{
    Voice v=start();
    voice_note(&v,-1);
    v.sound.hold=.1f;
    plug(&v,TRIG,PULSE);
    plug(&v,CLOCK_IN,PULSE);
    plug(&v,SAMPLE_IN,KEY_CV);
    Sound patch=v.sound;
    bool ok=true;
    for (int pass=0;pass<2;++pass) {
        if (pass) {
            voice_init(&v,rate,1978);
            v.sound=patch;
        }
        int edge=(int)ceil(rate/8); /* 4 Hz square */
        double sum=0;
        for (int i=0;i<=edge;++i) {
            double x=tick(&v,0,false,0);
            sum+=x*x;
            if (i==4095) printf("Startup %d: pre-trigger RMS %.5f\n",pass,sqrt(sum/4096));
            if (v.a.gate || v.b.gate || v.clock || v.volts[HOLD]!=0) ok=false;
            if (v.volts[PULSE]!=(i<edge?5:0)) ok=false;
        }
        if (sqrt(sum/(edge+1))>=1e-5) ok=false;
        tick(&v,0,false,0);
        assert(v.a.gate && v.b.gate && v.clock && fabs(v.volts[HOLD]-220/c3)<1e-5);
        assert(rms(&v,1024,0,false)>.03);
    }
    return ok;
}

static bool long_glide(void)
{
    Voice v=start();
    v.sound.glide=10;
    bool ok=true;
    for (int down=0;down<2;++down) {
        double target=down?220:440;
        voice_note(&v,down?57:69);
        rms(&v,(int)(2*rate),0,false);
        /* One time constant: retain about 37% of the interval in Hz. */
        if (fabs(fabs(v.freq1-target)-220/exp(1))>.1) ok=false;
        rms(&v,(int)(30*rate)-(int)(2*rate),0,false);
        double cents=1200*log2(v.freq1/target);
        printf("Glide to %.0f Hz after 30 s: %.5f Hz (%+.4f cents)\n",target,v.freq1,cents);
        if (fabs(cents)>=3) ok=false;
    }
    voice_note(&v,69);
    rms(&v,4096,0,false);
    v.sound.glide=0;
    tick(&v,0,false,0);
    assert(v.freq1==440 && v.freq2==440);
    return ok;
}

static bool long_decay(void)
{
    Voice v=start();
    v.sound.decay=10; v.sound.sustain=.99f;
    tick(&v,0,false,0);
    assert(v.b.value==1);
    int half=(int)(5*rate);
    rms(&v,half,0,false);
    float mid=v.b.value;
    Voice edit=v;
    rms(&v,half+1,0,false);
    float end=v.b.value;
    rms(&v,(int)(30*rate)-2*half-2,0,false);
    printf("Decay to 99%% at 5/10/30 s: %.6f %.6f %.6f\n",mid,end,v.b.value);
    edit.sound.sustain=.9f;
    tick(&edit,0,false,0);
    assert(fabs(edit.b.value-mid)<1e-5);
    rms(&edit,(int)rate,0,false);
    float changed=edit.b.value;
    edit.sound.decay=0;
    tick(&edit,0,false,0);
    assert(edit.b.value==.9f);
    return fabs(mid-.995)<1e-5 && end==.99f && v.b.value==.99f && fabs(changed-.985)<1e-5;
}

int main(void)
{
    setbuf(stdout,NULL);
    pitch();
    triggers();
    sample_hold();
    gain();
    mixer();
    ring_width();
    for (int model=0;model<=1;++model) {
        cutoff(model,HP_CV);
        cutoff(model,LP_CV);
    }
    bool clean=startup(), tuned=long_glide(), settled=long_decay();
    assert(clean);
    assert(tuned);
    assert(settled);
    printf("reference: routing assertions PASS, worst steady tone error %.3f cents\n",worst_cents);
}
