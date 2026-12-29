#include "midi.h"
#include "voice.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef NDEBUG
#error Integration tests require assertions
#endif

static const float rate=24000000.f/544;

static float render(Voice *v,int count,float wheel,bool pressed)
{
    double e=0;
    for (int i=0;i<count;++i) {
        float y=voice_sample(v,wheel,pressed,0);
        assert(isfinite(y) && fabsf(y)<=.65f);
        e+=y*y;
    }
    return (float)sqrt(e/count);
}

static void check_alias(void)
{
    /* Coherent 5.3 kHz saw: remove the four physical harmonics and DC.
       By Parseval all energy left over is off-harmonic. */
    enum { N=4096, BIN=493 };
    double errors[2]={0};
    for (int corrected=0;corrected<2;++corrected) {
        double re[5]={0},im[5]={0},e=0;
        for (int i=0;i<N;++i) {
            double p=(i*BIN%N)/(double)N;
            double y=corrected?saw(p,BIN/(float)N):2*p-1;
            e+=y*y;
            for (int k=0;k<=4;++k) {
                double t=6.283185307179586*p*k;
                re[k]+=y*cos(t); im[k]+=y*sin(t);
            }
        }
        for (int k=0;k<=4;++k) e-=(k?2:1)*(re[k]*re[k]+im[k]*im[k])/N;
        assert(e>0);
        errors[corrected]=e;
    }
    double improvement=10*log10(errors[0]/errors[1]);
    printf("Saw off-harmonic power improvement %.2f dB\n",improvement);
    assert(improvement>=12);
}

static void check_controls(void)
{
    Voice v;
    voice_init(&v,rate,42);
    Midi m;
    midi_init(&m);
    midi_key(&m,2,57);
    midi_usb_select(&m,MIDI_USB_HOST,0);
    midi_packet(&m,MIDI_USB_HOST,0x64459009,0);
    voice_note(&v,midi_highest(&m));
    v.sound.interval=0;
    v.sound.delay=8/rate; v.sound.attack1=4/rate;
    v.sound.hold=10/rate; v.sound.release2=0;
    render(&v,8,0,false);
    assert(v.volts[EG1]==-5 && v.volts[INV1]==5);
    render(&v,4,0,false);
    assert(v.volts[EG1]==0 && v.volts[INV1]==0);
    for (int i=0;i<4;++i) {
        v.sound.range1=v.sound.range2=i;
        v.sound.wave1=v.sound.wave2=i;
        render(&v,256,0,false);
        assert(fabsf(v.freq1-110*(1<<i))<.01f && v.freq2==2*v.freq1);
    }
    midi_disconnect(&m,MIDI_USB_HOST);
    voice_note(&v,midi_highest(&m));
    render(&v,512,0,false);
    assert(v.freq1==440 && v.volts[KEY_GATE]==0);
    midi_key(&m,2,-1);
    voice_note(&v,midi_highest(&m));
    render(&v,10,0,false);
    assert(v.b.value>0);
    render(&v,1,0,false);
    assert(!v.b.value);
}

static void check_routes(void)
{
    Voice v;
    voice_init(&v,rate,1234);
    assert(render(&v,512,0,false)==0);
    Patch p={0};
    assert(patch_set(&p,INITIAL,WHEEL,false));
    assert(voice_patch(&v,p));
    float drone=render(&v,4096,5,false);
    assert(drone>.005f);
    voice_note(&v,69);
    assert(patch_set(&p,INITIAL,0,true));
    assert(patch_set(&p,BOTH_HZ,WHEEL,false));
    assert(patch_set(&p,TWO_HZ,KEY_CV,false));
    assert(patch_set(&p,TRIG1,SWITCH,false));
    assert(patch_set(&p,CLOCK_IN,SWITCH,false));
    assert(patch_set(&p,SAMPLE_IN,WHEEL,false));
    assert(patch_set(&p,MOD_IN,RAMP,false));
    assert(patch_set(&p,MOD_GAIN,WHEEL,false));
    assert(patch_set(&p,TOTAL,MOD_OUT,false));
    v.sound.interval=0;
    assert(voice_patch(&v,p));
    render(&v,128,1,false);
    assert(fabsf(v.freq1-130.81278f)<.001f && v.freq2==220 && !v.a.gate && v.b.gate);
    render(&v,3,1,true);
    assert(v.volts[HOLD]==1 && v.a.gate && v.input[TOTAL]!=0);
    render(&v,512,2,true);
    assert(v.volts[HOLD]==1 && fabsf(v.freq1-261.62556f)<.001f);
    assert(voice_patch(&v,(Patch){0}));
    render(&v,128,0,false);
    assert(v.freq1==440 && v.input[TOTAL]==v.volts[RAMP]);
    Voice copy=v;
    p=(Patch){0};
    assert(patch_set(&p,LP_CV,PINK,false));
    assert(voice_patch(&v,p));
    double delta=0;
    for (int i=0;i<8192;++i) {
        float d=voice_sample(&v,0,false,0)-voice_sample(&copy,0,false,0);
        delta+=d*d;
    }
    assert(delta>1);
    printf("Drone RMS %.4f, pink -> LPF vs normal delta RMS %.4f\n",drone,sqrt(delta/8192));
    for (int i=1;i<JACK_COUNT;++i) {
        assert(jack[i].tag && jack[i].id);
        for (int j=1;j<i;++j) assert(strcmp(jack[i].id,jack[j].id));
    }
    for (int out=KEY_CV;out<JACK_COUNT;++out) {
        for (int in=1;in<KEY_CV;++in) patch_set(&p,in,out,true);
        assert(voice_patch(&v,p));
        render(&v,256,2,true);
        for (int in=1;in<KEY_CV;++in)
            assert(v.input[in]>=jack[in].min && v.input[in]<=jack[in].max);
    }
    p.from[TRIG]=255;
    assert(!voice_patch(&v,p) && v.sound.cables.from[TRIG]==AUDIO_OUT);
    p=(Patch){0};
    patch_set(&p,AUDIO_IN,AUDIO_OUT,false);
    patch_set(&p,ESP_IN,AUDIO_OUT,false);
    patch_set(&p,INITIAL,FOLLOW,false);
    assert(voice_patch(&v,p));
    v.sound.filters.hp_peak=v.sound.filters.lp_peak=1;
    render(&v,100000,0,false);
}

static void check_field(void)
{
    static uint16_t screen[240*240],tile[240*8];
    bool seen[JACK_COUNT]={false};
    for (int y=36;y<=191;y+=31) for (int x=22;x<=217;x+=39) {
        int j=bay_hit(x,y);
        assert(!j || !seen[j]); seen[j]=true;
    }
    for (int i=1;i<JACK_COUNT;++i) assert(seen[i]);
    Patch p={0}; Cursor c={.focus=PINK};
    assert(!operate(&c,&p,SELECT_JACK));
    focus_jack(&c,SAMPLE_IN);
    assert(!p.from[SAMPLE_IN]);
    assert(operate(&c,&p,SELECT_JACK));
    operate(&c,&p,SELECT_JACK);
    focus_jack(&c,WHITE);
    assert(!operate(&c,&p,SELECT_JACK) && p.from[SAMPLE_IN]==PINK && c.confirm);
    operate(&c,&p,CANCEL);
    assert(p.from[SAMPLE_IN]==PINK && !c.start);
    focus_jack(&c,SAMPLE_IN);
    assert(!operate(&c,&p,PULL) && p.from[SAMPLE_IN]==PINK && c.confirm==CONFIRM_PULL);
    assert(!operate(&c,&p,PULL) && p.from[SAMPLE_IN]==PINK);
    assert(!operate(&c,&p,CANCEL) && !c.confirm && p.from[SAMPLE_IN]==PINK);
    assert(!operate(&c,&p,PULL));
    focus_jack(&c,CLOCK_IN); assert(!c.confirm && p.from[SAMPLE_IN]==PINK);
    focus_jack(&c,SAMPLE_IN); assert(!operate(&c,&p,PULL));
    assert(operate(&c,&p,SELECT_JACK) && !p.from[SAMPLE_IN]);
    assert(operate(&c,&p,UNDO) && p.from[SAMPLE_IN]==PINK);
    patch_set(&p,CLOCK_IN,PULSE,false);
    patch_set(&p,LP_CV,HOLD,false);
    patch_set(&p,TRIG1,SWITCH,false);
    focus_jack(&c,LP_CV);
    assert(bay_draw(screen,0,0,240,240,&c,&p,true));
    for (int y=0;y<240;y+=8) {
        assert(bay_draw(tile,0,y,240,8,&c,&p,true));
        assert(!memcmp(tile,screen+y*240,sizeof tile));
    }
    FILE *f=fopen("build/patch.rgb565","wb");
    assert(f && fwrite(screen,sizeof screen,1,f)==1 && fclose(f)==0);
    assert(!operate(&c,&p,CLEAR) && p.from[LP_CV]);
    assert(operate(&c,&p,SELECT_JACK) && !p.from[LP_CV]);
    assert(operate(&c,&p,UNDO) && p.from[LP_CV]==HOLD);
    assert(operate(&c,&p,REDO) && !p.from[LP_CV]);
    for (int i=0;i<20;++i) {
        focus_jack(&c,WHEEL); assert(!operate(&c,&p,SELECT_JACK));
        focus_jack(&c,FREQ); assert(operate(&c,&p,SELECT_JACK));
        assert(!operate(&c,&p,PULL) && operate(&c,&p,SELECT_JACK));
    }
    for (int i=0;i<PATCH_DEPTH;++i) assert(operate(&c,&p,UNDO));
    assert(!operate(&c,&p,UNDO));
    for (int i=0;i<PATCH_DEPTH;++i) assert(operate(&c,&p,REDO));
    assert(!operate(&c,&p,REDO));
}

int main(void)
{
    check_field(); check_alias(); check_controls(); check_routes();
    printf("Voice %zu bytes, 34 sockets, 285 input/output pairs passed\n",sizeof(Voice));
}
