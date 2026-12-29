#include "factory.h"
#include "controls.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef NDEBUG
#error Factory fixtures require assertions
#endif

static const float rate=24000000.f/544;
enum { TICK=4412, WINDOWS=12, N=TICK*WINDOWS, BANDS=9 };
static float reference[3*N],other[3*N];

static bool section(unsigned i,const char *category)
{
    return i>=17 && !strcmp(factory_category(i),category);
}

static Voice start(unsigned index,int note)
{
    Voice v;
    voice_init(&v,rate,0x51de);
    assert(factory_load(index,&v.sound));
    voice_rack(&v,factory_rack(index));
    voice_note(&v,note);
    return v;
}

static void label(const char *s,unsigned max)
{
    assert(s && *s);
    unsigned n=0;
    while (n<=max && s[n]) {
        assert(strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -",s[n]));
        ++n;
    }
    assert(n<=max);
}

static void library(void)
{
    Sound init=initial_sound(),s=init;
    assert(!factory_load(0,NULL) && !factory_load(FACTORY_COUNT,&s));
    assert(!factory_load(UINT_MAX,&s) && !factory_name(UINT_MAX) && !factory_help(FACTORY_COUNT));
    assert(!factory_category(UINT_MAX) && !factory_category(FACTORY_COUNT));
    bool used[JACK_COUNT]={false};
    for (unsigned i=0;i<FACTORY_COUNT;i++) {
        label(factory_name(i),14);
        label(factory_help(i),34);
        label(factory_category(i),4);
        assert(strspn(factory_category(i),"ABCDEFGHIJKLMNOPQRSTUVWXYZ")==strlen(factory_category(i)));
        if (i>=17 && i<48) assert(section(i,i<29?"BASS":i<37?"LEAD":i<44?"PAD":i<46?"PERC":"FX"));
        for (unsigned j=0;j<i;j++) assert(strcmp(factory_name(i),factory_name(j)));
        Sound copy=init;
        assert(factory_load(i,&s) && patch_valid(&s.cables) && !s.filters.focus);
        for (int j=1;j<KEY_CV;j++) if (s.cables.from[j]) {
            assert(patch_set(&copy.cables,j,s.cables.from[j],false));
            used[j]=used[s.cables.from[j]]=true;
        }
        for (int p=0;p<PARAMS;p++) assert(control_set(&copy,p,control_get(&s,p)));
        s=init;
        assert(factory_load(i,&s) && !factory_load(FACTORY_COUNT,&s));
        const Sound *expected=i?&copy:&init;
        for (int p=0;p<PARAMS;p++) assert(control_get(&s,p)==control_get(expected,p));
        assert(!memcmp(s.cables.from,expected->cables.from,sizeof s.cables.from));
    }
    for (int j=1;j<JACK_COUNT;j++) assert(used[j]);
}

static float tone(int n,double hz,double peak)
{
    return (float)(peak*sin(6.283185307179586*hz*n/rate));
}

static double rms(const float *x,int count)
{
    double e=0;
    for (int n=0;n<count;n++) e+=x[n]*x[n];
    return sqrt(e/count);
}

/* Preserve the original A3 gestures. Give the new basses and leads their
   own registers and stretch all twelve measurement windows for slow pads. */
static int duration(unsigned i)
{
    return section(i,"PAD")?3*N:N;
}

static void render(unsigned i,int pull,float *out)
{
    int total=duration(i);
    Voice v=start(i,i==16?-1:section(i,"BASS")?45:section(i,"LEAD")?69:57);
    if (pull) assert(patch_set(&v.sound.cables,pull,NORMAL,true));
    for (int n=0;n<total;n++) {
        if (i==9 && n==5*TICK) voice_note(&v,64);
        if (i==12 && n==4*TICK) voice_note(&v,-1);
        if (i==28 && n%(3*TICK)==2*TICK) voice_note(&v,-1);
        if (i==28 && n%(3*TICK)==0) voice_note(&v,45);
        float wheel=i==6 || i>=17?10.f*n/total-5:i==10 && n>3*TICK?5:0;
        bool sw=n>=total/6 && n<7*total/12;
        out[n]=voice_sample(&v,wheel,sw,i==16?tone(n,220,.32):0);
        assert(isfinite(out[n]) && fabsf(out[n])<.65f);
    }
    if (pull || i==12 || i==13) return;
    if (section(i,"PAD")) {
        double body=rms(out+2*N,N);
        assert(body>.04 && rms(out,TICK)<.3*body);
    }
    voice_note(&v,-1);
    double tail=0;
    for (int n=0;n<total;n++) {
        float x=voice_sample(&v,0,false,0);
        assert(isfinite(x) && fabsf(x)<.4f);
        if (n>=3*TICK && n<5*TICK) tail+=x*x;
        if (n>total-TICK) assert(fabsf(x)<1e-5f);
    }
    if (section(i,"PAD")) assert(sqrt(tail/(2*TICK))>.015);
}

/* Level-independent time/timbre comparison: differences of adjacent
   octave-spaced lowpasses, RMS per time cell, unit vector per render. */
typedef struct { double cell[WINDOWS*BANDS]; } Profile;
static Profile profile(const float *x,int total)
{
    Profile result={0};
    double lp[BANDS-1]={0},a[BANDS-1],sum=0;
    for (int k=0;k<BANDS-1;k++) a[k]=1-exp(-6.283185307179586*(80<<k)/rate);
    for (int n=0;n<total;n++) {
        double last=0;
        for (int k=0;k<BANDS;k++) {
            double y=x[n];
            if (k<BANDS-1) y=lp[k]+=a[k]*(y-lp[k]);
            double e=(y-last)*(y-last);
            result.cell[n/(total/WINDOWS)*BANDS+k]+=e;
            sum+=e;
            last=y;
        }
    }
    assert(sum>0);
    for (int i=0;i<WINDOWS*BANDS;i++) result.cell[i]=sqrt(result.cell[i]/sum);
    return result;
}

static double separation(const Profile *profiles)
{
    double nearest=2;
    unsigned left=0,right=0;
    for (unsigned i=0;i<FACTORY_COUNT;i++) {
        for (unsigned j=0;j<i;j++) {
            double e=0;
            for (int k=0;k<WINDOWS*BANDS;k++) {
                double d=profiles[i].cell[k]-profiles[j].cell[k];
                e+=d*d;
            }
            if (sqrt(e)<nearest) { nearest=sqrt(e); left=j; right=i; }
        }
    }
    printf("closest %u vs %u %.4f\n",left,right,nearest);
    return nearest;
}

static void audition(void)
{
    Profile profiles[FACTORY_COUNT];
    double min_change=1;
    unsigned cables=0;
    for (unsigned i=0;i<FACTORY_COUNT;i++) {
        render(i,0,reference);
        int total=duration(i);
        double level=rms(reference,total),peak=0;
        for (int n=0;n<total;n++) peak=fmax(peak,fabs(reference[n]));
        profiles[i]=profile(reference,total);
        printf("%2u %-14s rms %.4f peak %.4f",i,factory_name(i),level,peak);
        Sound s;
        assert(factory_load(i,&s));
        for (int j=1;j<KEY_CV;j++) if (s.cables.from[j]) {
            render(i,j,other);
            for (int n=0;n<total;n++) other[n]-=reference[n];
            double change=rms(other,total);
            min_change=fmin(min_change,change);
            printf(" %s %.4f",jack[j].tag,change);
            ++cables;
        }
        puts("");
        assert(level>.035 && level<.17 && peak<.4);
    }
    printf("%u cable pulls, smallest RMS change %.5f\n",cables,min_change);
    assert(separation(profiles)>.10 && min_change>.003);
}

/* Measure the actual filter output, not the cutoff control or VCO readout. */
static double crossing_hz(const float *x,int count)
{
    double first=0,last=0;
    int up=0;
    for (int n=1;n<count;n++) if (x[n-1]<0 && x[n]>=0) {
        last=n-x[n]/(x[n]-x[n-1]);
        if (!up++) first=last;
    }
    assert(up>10);
    return rate*(up-1)/(last-first);
}

static double cents(double hz,double target)
{
    return 1200*log2(hz/target);
}

static double line(const float *x,int count,double hz)
{
    double re=0,im=0;
    for (int n=0;n<count;n++) {
        double phase=6.283185307179586*hz*n/rate;
        re+=x[n]*cos(phase);
        im+=x[n]*sin(phase);
    }
    return 2*hypot(re,im)/count;
}

static void contours(void)
{
    render(1,0,reference);
    double ratio=rms(reference,TICK)/rms(reference+5*TICK,TICK);
    assert(ratio>1.5);
    Voice v=start(2,57);
    voice_sample(&v,0,false,0);
    assert(fabs(cents(v.freq2,v.freq1)-9)<.01);
    v=start(3,57);
    voice_sample(&v,0,false,0);
    assert(fabs(cents(v.freq1,220)+300)<1);
    for (int n=0;n<TICK;n++) voice_sample(&v,0,false,0);
    assert(fabs(cents(v.freq1,220))<1);

    render(4,0,reference);
    double f2=440*exp2(5.4/12);
    double minus=line(reference,3*TICK,f2-220),plus=line(reference,3*TICK,f2+220);
    printf("bass attack/body %.2f; ring difference/sum %.4f/%.4f\n",ratio,minus,plus);
    assert(minus>.04 && plus>.04 && line(reference,3*TICK,220)<.02);

    for (int test=0;test<4;test++) {
        v=start(test?6:5,57);
        assert(!v.sound.mix1 && !v.sound.mix2);
        for (int n=0;n<N;n++) reference[n]=voice_sample(&v,test?5*(test-2):0,false,0);
        double target=test?330<<(test-1):110;
        double hz=crossing_hz(reference+N/2,N/2);
        printf("%s %.3f Hz (%+.3f cents)\n",test?"LP":"HP",hz,cents(hz,target));
        assert(fabs(cents(hz,target))<3 && rms(reference+N/2,N/2)>.025);
    }
}

static void performance(void)
{
    for (int i=7;i<=8;i++) {
        Voice v=start(i,57);
        int changes=0;
        float low=0,high=0;
        for (int n=0;n<N;n++) {
            float before=v.volts[HOLD],source=v.volts[i==7?WHITE:PINK];
            voice_sample(&v,0,false,0);
            if (v.volts[HOLD]!=before) {
                assert(v.clock && v.volts[HOLD]==source);
                low=fminf(low,source); high=fmaxf(high,source);
                ++changes;
            }
        }
        printf("%s %d steps %.2f..%.2f V\n",factory_name(i),changes,low,high);
        assert(changes==(i==7?7:11) && high-low>1);
    }
    Voice anchor=start(9,57);
    for (int n=0;n<3*TICK;n++) {
        if (n==2*TICK) voice_note(&anchor,69);
        voice_sample(&anchor,0,n>=TICK && n<2*TICK,0);
    }
    assert(anchor.freq1==440 && anchor.freq2==110);

    Voice lead=start(10,57);
    Patch saved=lead.sound.cables,unplugged=saved;
    assert(patch_set(&unplugged,TOTAL,NORMAL,true));
    /* With zero wheel, unplugging TOTAL restores MG. Repatch and compare
       centre, negative and positive wheel after the 96-sample transition. */
    for (int pass=0;pass<4;pass++) {
        assert(voice_patch(&lead,pass==1?unplugged:saved));
        float lo=1000,hi=0;
        for (int n=0;n<4*TICK;n++) {
            voice_sample(&lead,pass==2?-5:pass==3?5:0,false,0);
            if (n>TICK) { lo=fminf(lo,lead.freq1); hi=fmaxf(hi,lead.freq1); }
        }
        double span=cents(hi,lo);
        assert(fabs(span-((pass&1)?72:0))<.1);
    }
    Voice split=start(11,57);
    for (int n=0;n<N;n++) {
        voice_sample(&split,0,n>=TICK && n<6*TICK,0);
        assert(split.b.gate);
        if (n==5*TICK) assert(split.a.value==1 && split.input[HP_CV]==0 && split.input[LP_CV]==0);
    }
    assert(!split.a.gate && split.input[HP_CV]==-5 && split.input[LP_CV]==5);

    Voice drone=start(12,-1),clocked=start(13,-1);
    int gates=0;
    for (int n=0;n<N;n++) {
        reference[n]=voice_sample(&drone,0,false,0);
        bool gate=clocked.b.gate;
        other[n]=voice_sample(&clocked,0,false,0);
        assert(clocked.a.gate==clocked.b.gate);
        /* Ignore the initially zero PULSE tap before its first publication. */
        gates+=n>0 && !gate && clocked.b.gate;
    }
    printf("free run: %d pulses, clocked RMS %.4f drone RMS %.4f\n",gates,rms(other,N),rms(reference,N));
    assert(rms(other,TICK/2)<.0001);
    assert(gates==5 && rms(other,N)>.03 && rms(reference,N)>.03);
    assert(!drone.b.gate && drone.input[INITIAL]==5);
}

static void processor(void)
{
    render(15,0,reference);
    assert(rms(reference,TICK/2)==0 && rms(reference+2*TICK,TICK)>.05);
    Voice v=start(16,69); /* A held key must not bypass ESP trigger. */
    for (int n=0;n<TICK;n++) assert(voice_sample(&v,0,false,0)==0);
    double previous=0;
    for (int pass=0;pass<2;pass++) {
        double hz=pass?330:220,peak=pass?.48:.2;
        for (int n=0;n<4*TICK;n++) reference[n]=voice_sample(&v,0,false,tone(n,hz,peak));
        assert(v.a.gate && v.b.gate && v.esp.confidence>.95);
        assert(v.input[LP_CV]>previous+.5 && fabs(cents(v.freq1,2*hz))<3);
        double octave=line(reference+2*TICK,2*TICK,2*hz);
        printf("ESP %.0f Hz -> %.3f Hz, tracked amplitude %.4f, follower %.2f V\n",
               hz,v.freq1,octave,v.input[LP_CV]);
        assert(octave>.025);
        previous=v.input[LP_CV];
    }
    for (int n=0;n<5*TICK;n++) other[n]=voice_sample(&v,0,false,0);
    assert(!v.a.gate && !v.b.gate && rms(other+4*TICK,TICK)<1e-5);
}

static void expansion(void)
{
    /* No new self-playing patches, even with both manual sources active. */
    for (unsigned i=17;i<FACTORY_COUNT;i++) {
        Voice v=start(i,-1);
        for (int n=0;n<3*TICK;n++) assert(voice_sample(&v,5,true,0)==0);
    }
    Voice punch=start(22,45),reed=start(32,69),skip=start(34,69);
    int flips=0;
    for (int n=0;n<N;n++) {
        voice_sample(&punch,0,false,0);
        voice_sample(&reed,0,n>=3*TICK && n<7*TICK,0);
        float old=skip.freq1;
        voice_sample(&skip,0,false,0);
        if (n==3) assert(fabs(cents(punch.freq1,55)-1200)<3);
        if (n>TICK) assert(fabs(cents(punch.freq1,55))<1);
        if (n==2*TICK || n==10*TICK) assert(fabs(cents(reed.freq1,440))<1);
        if (n==6*TICK) assert(fabs(cents(reed.freq1,440)-100)<1);
        /* One second starting after the first pulse tap is published. */
        if (n>1 && n<=1+(int)roundf(rate) && old!=skip.freq1) {
            assert(fabs(fabs(cents(skip.freq1,old))-700)<1);
            flips++;
        }
    }
    assert(flips==14);
    /* A 50 ms tap: short bass release and extended drum tails. */
    const unsigned taps[]={22,44,45};
    for (unsigned k=0;k<sizeof taps/sizeof *taps;k++) {
        Voice v=start(taps[k],45);
        for (int n=0;n<6*TICK;n++) {
            if (n==TICK/2) voice_note(&v,-1);
            reference[n]=voice_sample(&v,0,false,0);
            assert(fabsf(reference[n])<.4f);
        }
        assert(rms(reference,TICK)>.05);
        double body=rms(reference+TICK,TICK);
        assert(taps[k]==22?body<.005:body>.02);
        assert(rms(reference+5*TICK,TICK)<1e-5);
    }
}

/* Coarse host throughput, no target deadline inferred from clock(). */
static void benchmark(void)
{
    Profile neutral[FACTORY_COUNT];
    clock_t begin=clock();
    double peak=0,quietest=1;
    for (unsigned i=0;i<FACTORY_COUNT;i++) {
        const int notes[]={section(i,"BASS")?40:45,57,section(i,"LEAD")?76:section(i,"BASS")?45:69};
        for (int k=0;k<3;k++) {
            Voice v=start(i,notes[k]);
            for (int n=0;n<N;n++) {
                float x=voice_sample(&v,0,false,i==16?tone(n,110<<k,.32):0);
                assert(isfinite(x));
                reference[n]=x;
                peak=fmax(peak,fabs(x));
            }
            quietest=fmin(quietest,rms(reference,N));
            if (k==1) neutral[i]=profile(reference,N);
        }
    }
    double seconds=(clock()-begin)/(double)CLOCKS_PER_SEC;
    printf("held: min RMS %.4f max peak %.4f; %.2f s audio in %.3f host s\n",
           quietest,peak,3.*N*FACTORY_COUNT/rate,seconds);
    assert(quietest>.02 && peak<.4);
    assert(separation(neutral)>.10);
}

int main(void)
{
    setbuf(stdout,NULL);
    library();
    audition();
    contours();
    performance();
    processor();
    expansion();
    benchmark();
    puts("factory: PASS");
    return 0;
}
