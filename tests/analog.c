#include "controls.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { FS=48000, N=12000 };
static const double tau=6.283185307179586;
static float data[N];

static double line(int hz)
{
    double r=0,i=0;
    for (int j=0;j<N;++j) {
        double p=tau*j*hz/FS;
        r+=data[j]*cos(p); i+=data[j]*sin(p);
    }
    return 2*hypot(r,i)/N;
}

static void spectrum(int model,int hp,float drive,float level,double out[3])
{
    AmFilter f={0};
    for (int j=-N;j<N;++j) {
        float x=level*sinf((float)(tau*1000*j/FS));
        float y=am_filter_driven(&f,x,1000,.8f,FS,hp,model,drive);
        if (j>=0) data[j]=y;
    }
    double fundamental=line(1000),power=0;
    for (int i=2;i<=8;++i) { double a=line(i*1000); power+=a*a; }
    out[0]=fundamental/level; out[1]=100*line(2000)/fundamental; out[2]=100*sqrt(power)/fundamental;
}

static double two_tone(int model,float drive)
{
    AmFilter hp={0},lp={0};
    for (int j=-N;j<N;++j) {
        float x=.31f*(sinf((float)(tau*600*j/FS))+sinf((float)(tau*848*j/FS)));
        float mid=am_filter_driven(&hp,x,500,.6f,FS,1,model,drive);
        float y=am_filter_driven(&lp,mid,1250,.65f,FS,0,model,drive);
        assert(isfinite(y) && fabs(y)<=2);
        if (j>=0) data[j]=y;
    }
    return 20*log10(hypot(line(352),line(1096))/hypot(line(600),line(848)));
}

static void saturation(void)
{
    for (int model=0;model<2;++model) {
        for (int hp=0;hp<2;++hp) {
            double quiet[3],hot[3],base[3];
            spectrum(model,hp,0,.7f,base);
            spectrum(model,hp,1,.02f,quiet);
            spectrum(model,hp,1,.7f,hot);
            printf("%d %s: driven quiet/hot gain %.2f/%.2f dB; hot H2 %.3f%%, THD %.3f -> %.3f%%\n",
                   model,hp?"HP":"LP",20*log10(quiet[0]),20*log10(hot[0]),hot[1],base[2],hot[2]);
            assert(hot[1]>.01 && hot[2]>base[2] && hot[0]<quiet[0]);
            AmFilter f={0};
            int edges=0;
            float prev=0;
            for (int i=0;i<2*FS;i++) {
                float y=am_filter_driven(&f,0,500,1,FS,hp,model,1);
                if (i>=FS && y>0 && prev<=0) ++edges;
                prev=y;
            }
            assert(edges>=499 && edges<=501);
        }
        double ref=two_tone(model,0),im=two_tone(model,1);
        printf("%d HP->LP IM3 %.2f -> %.2f dBc\n",model,ref,im);
        assert(im>ref+3);
    }
}

static Voice start(void)
{
    Voice v;
    voice_init(&v,FS,1978);
    v.sound=(Sound){.filters={50,0,15000,0,PANEL_BUFFERED,0},.range1=2,.range2=1,
        .mix1=.1f,.sustain=1,.mg_hz=4,.shape=.5f,.low_cut=50,.high_cut=5000,.cv_adjust=1};
    voice_note(&v,69);
    return v;
}

static void drift(void)
{
    Voice a=start(),b=a;
    a.analog.drift=b.analog.drift=100;
    b.sound.wave1=3;
    double lo=10,hi=-10,diff=0,last=0;
    for (int i=0;i<FS*16;i++) {
        if (i==FS*4) { voice_note(&b,-1); voice_note(&b,69); }
        voice_sample(&a,0,false,0); voice_sample(&b,0,false,0);
        assert(a.freq1==b.freq1 && a.freq2==b.freq2);
        double x=1200*log2(a.freq1/440.),y=1200*log2(a.freq2/440.);
        assert(fabs(x)<1.81 && fabs(y)<1.81 && fabs(x-last)<.002);
        last=x; lo=fmin(lo,x); hi=fmax(hi,x); diff=fmax(diff,fabs(x-y));
    }
    assert(lo<-.3 && hi>.3 && diff>.5);
    printf("16 s A4 drift %.3f..%+.3f cents, max oscillator separation %.3f cents\n",lo,hi,diff);
}

static double wave(int osc,int kind,int amount,float width,int bin)
{
    Voice v=start();
    v.analog.character=amount;
    if (osc) {
        v.sound.wave2=kind; v.sound.mix1=0; v.sound.mix2=.1f;
        if (kind==3) v.sound.interval=12*log2f(640.f/440);
    } else v.sound.wave1=kind;
    v.sound.width=width;
    for(int j=-N;j<N;++j) {
        float y=voice_sample(&v,0,false,0);
        if(j>=0)data[j]=y;
    }
    return line(bin);
}

static void shapes(void)
{
    double tri=wave(0,0,0,0,880),skew=wave(0,0,100,0,880);
    assert(skew>tri+.0001);
    double saw1=wave(0,1,100,0,440),saw2=wave(1,0,100,0,440);
    assert(fabs(saw1-saw2)>1e-6);
    double full=wave(0,2,100,0,440),half=wave(0,2,100,.5f,440),off=wave(0,2,100,1,440);
    assert(full>half && half>.005 && off<1e-7);
    double null=wave(1,3,100,0,640),bleed=wave(1,3,100,.5f,640);
    assert(bleed>.005 && null<bleed*.1 && line(200)>.002 && line(1080)>.002);
    double carrier=wave(1,3,100,1,640);
    assert(carrier>bleed);
    printf("Triangle H2 %.6f -> %.6f; pulse H1 %.5f/%.5f/%.5f; ring carrier %.5f/%.5f/%.5f\n",
           tri,skew,full,half,off,null,bleed,carrier);
    Voice v=start(); v.sound.wave1=2; v.sound.wave2=3; v.sound.mix2=1;
    v.analog=(Analog){100,100,100};
    for(int i=0;i<FS*2;i++) {
        if (!(i%251)) v.sound.width=1-v.sound.width;
        if (!(i%4096)) v.sound.filters.model=(i/4096)&1;
        v.sound.filters.hp_peak=v.sound.filters.lp_peak=1;
        float prior=v.color.width;
        float x=voice_sample(&v,0,false,0);
        assert(isfinite(x)&&fabsf(x)<=.65f);
        if(i>0) assert(fabsf(v.color.width-prior)<.0042f);
    }
}

static void knobs(void)
{
    Sound s=initial_sound();
    int ids[]={HP_FREQ,LP_FREQ,HP_PEAK,LP_PEAK,WIDTH,MIX1,MIX2,INTERVAL,CENTS};
    for (unsigned j=0;j<sizeof ids/sizeof *ids;++j) {
        int id=ids[j];
        assert(control_cc(&s,id,0));
        for (int i=0;i<50;++i) assert(control_turn(&s,id,1,false,true));
        float halfway=control_get(&s,id);
        assert(control_cc(&s,id,64) && halfway==control_get(&s,id));
        if (id==LP_FREQ || id==HP_FREQ) assert(halfway==500);
        assert(control_turn(&s,id,50,false,true));
        for (int i=0;i<50;++i) assert(control_turn(&s,id,-1,false,true));
        assert(halfway==control_get(&s,id));
    }
}

int main(void)
{
    setbuf(stdout,NULL);
    saturation(); drift(); shapes(); knobs();
    puts("Analog response passed");
}
