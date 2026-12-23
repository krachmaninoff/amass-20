/* MS-20 service manual, §7-2, §7-3 and §7-4. Use the complete voice output,
   including the second filter, VCA, DC blocker and output protection. */
#include "controls.h"
#include "bank.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Voice fixture(float rate,int model)
{
    Voice v;
    voice_init(&v,rate,1978);
    v.sound=(Sound){.filters={50,0,15000,0,model,0},.range1=2,.range2=1,
                    .wave1=2,.wave2=1,.sustain=1,.shape=.5f,.mg_hz=4,
                    .gain=1,.low_cut=50,.high_cut=5000,.cv_adjust=1};
    voice_note(&v,60);
    return v;
}

static double cents(double actual,double ideal)
{
    return fabs(1200*log2(actual/ideal));
}

static double measure(Voice *v)
{
    int n=(int)v->rate;
    double prior=0,first=0,last=0,sum=0;
    int edges=0;
    bool armed=false;
    for (int i=-n;i<n;i++) {
        double x=voice_sample(v,0,false,0);
        assert(isfinite(x) && fabs(x)<=.65);
        if (i>=0) {
            sum+=x*x;
            /* The HP-filtered 32' square decays to zero between edges.
               Reject low-level ringing with a Schmitt crossing detector. */
            if (x<-.02) armed=true;
            if (armed && x>=.02) {
                armed=false;
                last=i-(x-.02)/(x-prior);
                if (!edges++) first=last;
            }
        }
        prior=x;
    }
    assert(edges>20 && sum/n>1e-5);
    return (edges-1)*v->rate/(last-first);
}

static Voice probe(float rate,int model,int slot)
{
    Voice v=fixture(rate,model);
    Sound *s=&v.sound;
    if (slot>=6) {
        assert(control_cc(s,HP_FREQ,64) && control_cc(s,LP_FREQ,64));
        assert(control_set(s,slot==6?HP_PEAK:LP_PEAK,1));
    } else {
        if (slot==0 || slot==2 || slot==3) s->mix1=1;
        else s->mix2=1;
        if (slot==2) s->wave1=0;
        if (slot==3) s->wave1=1;
        if (slot==4) s->wave2=2;
        if (slot==5) { s->wave2=3; s->interval=6; }
    }
    return v;
}

static void check(float rate,int model)
{
    Voice v=fixture(rate,model);
    double mid[2],worst[2]={0},at8[2]={0},cv[4],loop=0;
    for (int hp=0;hp<2;++hp) {
        v=probe(rate,model,hp?6:7);
        mid[hp]=measure(&v);
    }
    for (int osc=0;osc<2;++osc) for (int scale=0;scale<4;++scale) {
        for (int c=0;c<4;++c) {
            v=probe(rate,model,osc);
            if (osc) v.sound.range2=scale;
            else v.sound.range1=scale;
            voice_note(&v,48+12*c);
            double ideal=ldexp(130.8127826502993,c+scale+osc-2);
            double error=cents(measure(&v),ideal);
            worst[osc]=fmax(worst[osc],error);
            if (scale+osc==2) at8[osc]=fmax(at8[osc],error);
            cv[c]=v.volts[KEY_CV];
        }
    }
    v=fixture(rate,model);
    assert(patch_set(&v.sound.cables,BOTH_HZ,KEY_CV,false));
    for (int key=48;key<=84;++key) {
        voice_note(&v,key);
        for (int i=0;i<4;i++) voice_sample(&v,0,false,0);
        double ideal=440*exp2((key-69)/12.);
        loop=fmax(loop,cents(v.freq1,ideal));
        loop=fmax(loop,cents(v.freq2,ideal));
    }
    printf("%.1f model %d: HP/LP %.4f/%.4f Hz; VCO1/2 worst %.4f/%.4f cents (8 ft %.4f/%.4f); KEY %.4f %.4f %.4f %.4f V; loop %.4f cents\n",
           rate,model,mid[1],mid[0],worst[0],worst[1],at8[0],at8[1],cv[0],cv[1],cv[2],cv[3],loop);
    fflush(stdout);
    for (int i=0;i<2;++i) {
        assert(at8[i]<2 && worst[i]<3);
        assert(cents(mid[i],500)<.05);
    }
    for (int i=1;i<4;++i) assert(fabs(cv[i]/cv[i-1]-2)<1e-5);
    assert(loop<.01);
    for (int osc=0;osc<2;++osc) for (int sign=-1;sign<=1;sign+=2) {
        v=probe(rate,model,osc);
        v.sound.cents=100*sign;
        v.sound.interval=12*sign;
        double target=2*130.8127826502993*exp2(sign*(osc+1./12));
        assert(cents(measure(&v),target)<2);
    }
}

static void check_probes(bool write_bank)
{
    static const char *names[]={"VCO1 SQR","VCO2 SQR","VCO1 TRI","VCO1 SAW",
                                "VCO2 PLS","RING SIX","HP 500","LP 500"};
    Bank bank={0},restored;
    uint8_t bytes[BANK_BYTES];
    for (int i=0;i<16;++i) {
        char name[BANK_NAME_MAX+1];
        int n=snprintf(name,sizeof name,"%s %s",i<8?"EARLY":"LATE",names[i%8]);
        assert(n>0 && n<=BANK_NAME_MAX);
        Voice v=probe(48000,i/8,i%8);
        assert(bank_put(&bank,i,name,&v.sound));
    }
    assert(bank_encode(&bank,bytes) && bank_decode(&restored,bytes,sizeof bytes));
    for (int i=0;i<16;++i) {
        Voice v=fixture(48000,i/8);
        assert(bank_get(&restored,i,&v.sound));
        double power=0;
        for (int n=0;n<48000;++n) { double y=voice_sample(&v,0,false,0); power+=y*y; }
        assert(power>1 && isfinite(power));
    }
    if (!write_bank) return;
    const char *path="build/AMASS-20-calibration.am20bank";
    FILE *f=fopen(path,"wbx");
    if (!f) { perror(path); exit(1); }
    size_t written=fwrite(bytes,1,sizeof bytes,f);
    int status=fclose(f);
    assert(written==sizeof bytes && status==0);
    puts(path);
}

int main(int argc,char **argv)
{
    if (argc>2 || (argc==2 && strcmp(argv[1],"--bank"))) return 2;
    for (int id=HP_FREQ;id<=LP_FREQ;id+=2) {
        Sound s=initial_sound();
        float prev=0;
        for (int cc=0;cc<=127;cc++) {
            assert(control_cc(&s,id,cc));
            float hz=control_get(&s,id);
            float dial=cc<=64?cc/128.f:.5f+(cc-64)/126.f;
            assert(hz>prev && fabsf(cutoff_position(hz)-dial)<.00001f);
            if (cc==0 || cc==64 || cc==127) assert(hz==(!cc?50:cc==64?500:15000));
            prev=hz;
        }
    }
    for (int model=0;model<2;++model) {
        check(24000000.f/544,model);
        check(48000,model);
    }
    check_probes(argc==2);
    return 0;
}
