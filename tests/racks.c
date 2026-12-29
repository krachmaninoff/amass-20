#include "engine.h"
#include "factory.h"
#include "controls.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { N=8192 };
static float rendered[RACK_COUNT][N],scratch[N];
static Voice voice;

static float render(unsigned id,Sound sound,float *out)
{
    voice_init(&voice,24000000.f/544,1978);
    voice_rack(&voice,id);
    voice.sound=sound;
    voice_note(&voice,57);
    double sum=0;
    for (int i=0;i<N;++i) {
        float y=voice_sample(&voice,3.8f,false,0);
        assert(isfinite(y) && fabsf(y)<=.65f);
        out[i]=y;
        sum+=y*y;
    }
    return (float)sqrt(sum/N);
}

static float distance(const float *a,const float *b)
{
    double sum=0;
    for (int i=0;i<N;++i) { double d=a[i]-b[i]; sum+=d*d; }
    return (float)sqrt(sum/N);
}

int main(void)
{
    Sound init=initial_sound();
    float closest=1;
    for (unsigned id=0;id<RACK_COUNT;++id) {
        assert(strlen(racks[id].shape)==16);
        float rms=render(id,init,rendered[id]);
        assert(rms>.003f && rms<.5f);
        for (unsigned other=0;other<id;++other)
            closest=fminf(closest,distance(rendered[id],rendered[other]));
        if (!id) continue;
        const int in[]={MOD_IN,MOD_GAIN,AUDIO_IN},out[]={PULSE,WHEEL,MOD_OUT};
        printf("%-10s RMS %.4f  cable deltas",racks[id].name,rms);
        for (int i=0;i<3;++i) {
            Sound s=init;
            assert(patch_set(&s.cables,in[i],out[i],false));
            render(id,s,scratch);
            float delta=distance(rendered[id],scratch);
            printf(" %.5f",delta);
            fflush(stdout);
            assert(delta>.00005f);
        }
        puts("");
        for (int model=0;model<2;++model) {
            Sound s=init;
            s.filters.model=model;
            s.filters.lp_peak=s.filters.hp_peak=1;
            s.width=model;
            for (int j=1;j<KEY_CV;++j) s.cables.from[j]=j%2?MOD_OUT:AUDIO_OUT;
            render(id,s,scratch);
        }
    }
    assert(closest>.002f);
    printf("Closest pair RMS distance %.6f\n",closest);
    /* A program may deliberately mute the oscillator bus. Check boundedness,
       not mandatory audible differences, for the full program cross-product. */
    for (unsigned id=0;id<RACK_COUNT;++id) for (int i=0;i<FACTORY_COUNT;++i) {
        Sound s;
        assert(factory_load(i,&s));
        render(id,s,scratch);
        assert(patch_valid(&voice.sound.cables));
        assert(voice.rack.id==id);
    }
    printf("%d rack/program combinations passed\n",RACK_COUNT*FACTORY_COUNT);
    static Engine engine;
    int32_t block[512];
    engine_init(&engine,24000000.f/544);
    engine_key(&engine,0,60);
    engine_render(&engine,block,NULL,256,4096,0);
    uint32_t now=256*544;
    for (unsigned i=0;i<128;++i) {
        engine_rack(&engine,i%RACK_COUNT);
        engine_render(&engine,block,NULL,19,4096,now);
        now+=19*544;
        assert(engine.note==60 && engine.voice.gate);
        for (int k=0;k<PARAMS;++k) assert(control_get(&engine.target,k)==control_get(&init,k));
        assert(!memcmp(&engine.target.cables,&init.cables,sizeof(Patch)));
    }
    engine_render(&engine,block,NULL,256,4096,now);
    assert(engine.voice.rack.id==RACK_COUNT-1 && !engine.fade);
    engine_rack(&engine,RACK_COUNT);
    assert(engine.rack==RACK_COUNT-1);
    engine_panic(&engine);
    assert(engine.voice.rack.id==RACK_COUNT-1 && engine.muted);
}
