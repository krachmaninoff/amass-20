#include "patch.h"

/* Nominal virtual volts. Unknown ESP AC levels use prototype +/-1. */
const JackInfo jack[JACK_COUNT] = {
    [BOTH_HZ]={"osc.pitch_both_hz","VCO12","KEY CV",HZ_V,0,8},
    [TWO_HZ]={"osc2.pitch_hz","VCO2","VCO12",HZ_V,0,8},
    [FREQ]={"osc.pitch_oct","FREQ","EG1",OCT_V,-5,5},
    [AUDIO_IN]={"filter.audio_in","EXT","ADD TO MIX",SOUND,-1.5f,1.5f},
    [HP_CV]={"hpf.cutoff_cv","HPF","EG2",CUTOFF,-5,5},
    [LP_CV]={"lpf.cutoff_cv","LPF","EG2",CUTOFF,-5,5},
    [TOTAL]={"mod.total_ext","TOTAL","MG TRI",BIPOLAR,-5,5},
    [INITIAL]={"amp.initial_cv","GAIN","ADD TO EG2",POSITIVE,0,5},
    [TRIG]={"eg.trigger_both","TRIG","KEY GATE",CONTACT,0,5},
    [TRIG1]={"eg1.trigger","TRG1","TRIG",CONTACT,0,5},
    [CLOCK_IN]={"sh.clock","CLOCK","OPEN",CONTACT,0,5},
    [SAMPLE_IN]={"sh.sample","SAMP","0 V",BIPOLAR,-2.5f,2.5f},
    [MOD_GAIN]={"mvca.cv","CTRL","EG1",POSITIVE,0,5},
    [MOD_IN]={"mvca.signal","SIG","0 V",BIPOLAR,-5,5},
    [ESP_IN]={"esp.input","INPUT","SILENT",SOUND,-1,1},
    [KEY_CV]={"key.pitch","KEY",0,HZ_V,0,8},
    [KEY_GATE]={"key.gate","GATE",0,CONTACT,0,5},
    [EG1]={"eg1.normal","EG1",0,NEGATIVE,-5,0},
    [INV1]={"eg1.inverse","REV1",0,POSITIVE,0,5},
    [INV2]={"eg2.inverse","REV2",0,POSITIVE,0,5},
    [RAMP]={"mg.ramp_tri","TRI",0,BIPOLAR,-2.5f,2.5f},
    [PULSE]={"mg.variable_pulse","PULS",0,POSITIVE,0,5},
    [WHITE]={"noise.white","WHITE",0,SOUND,-2.5f,2.5f},
    [PINK]={"noise.pink","PINK",0,SOUND,-2.5f,2.5f},
    [HOLD]={"sh.output","HOLD",0,BIPOLAR,-2.5f,2.5f},
    [MOD_OUT]={"mvca.output","VCA",0,BIPOLAR,-5,5},
    [WHEEL]={"manual.wheel","WHEEL",0,BIPOLAR,-5,5},
    [SWITCH]={"manual.switch","SW",0,CONTACT,0,5},
    [AMP]={"esp.amp","AMP",0,SOUND,-1,1},
    [BAND]={"esp.band","BAND",0,SOUND,-1,1},
    [PITCH]={"esp.pitch","CV",0,HZ_V,0,8.4f},
    [FOLLOW]={"esp.env","ENV",0,POSITIVE,0,5},
    [DETECT]={"esp.trigger","TRIG",0,CONTACT,0,5},
    [AUDIO_OUT]={"main.audio_out","OUT",0,SOUND,-1,1}
};

bool patch_valid(const Patch *p)
{
    if (!p || p->from[0]) return false;
    for (int i=1; i<KEY_CV; ++i)
        if (p->from[i] && !outlet(p->from[i])) return false;
    return true;
}

bool patch_set(Patch *p, int input, int output, bool replace)
{
    if (!p || !inlet(input) || (output && !outlet(output))) return false;
    if (p->from[input]==output || (p->from[input] && !replace)) return false;
    p->from[input]=(uint8_t)output;
    return true;
}

void focus_jack(Cursor *c, int j)
{
    if ((inlet(j) || outlet(j)) && j!=c->focus) {
        c->focus=j;
        c->confirm=0;
    }
}

void patch_step(Cursor *c,const Patch *p,int delta)
{
    if (c->start || !delta) return;
    int ids[KEY_CV], count=0, at=-1;
    for (int i=1;i<KEY_CV;++i) if (p->from[i]) {
        if (i==c->focus) at=count;
        ids[count++]=i;
    }
    if (at<0 && delta<0) at=0;
    if (count) focus_jack(c,ids[(at+count+delta%count)%count]);
}

bool operate(Cursor *c, Patch *p, enum Action action)
{
    Patch before=*p;
    int j=c->focus;
    if (action==CANCEL) {
        c->start=c->confirm=0;
        return false;
    }
    if (c->confirm==CONFIRM_PULL) {
        if (action!=SELECT_JACK) return false;
        c->confirm=0;
        if (!patch_set(p,j,NORMAL,true)) return false;
        if (c->view==PATCH_ROUTES) c->view=PATCH_GRID; /* FX now undoes the pull. */
    } else if (action==CLEAR || (action==SELECT_JACK && c->confirm==CONFIRM_CLEAR)) {
        if (c->confirm!=CONFIRM_CLEAR) {
            c->start=0;
            c->confirm=CONFIRM_CLEAR;
            return false;
        }
        *p=(Patch){0};
        if (c->view==PATCH_ROUTES) c->view=PATCH_GRID;
    } else if (action==UNDO || action==REDO) {
        if (action==UNDO) {
            if (!c->past) return false;
            --c->past; ++c->future;
        } else if (!c->future) return false;
        *p=c->history[c->past];
        c->history[c->past]=before;
        if (action==REDO) { ++c->past; --c->future; }
        c->start=c->confirm=0;
        return true;
    } else if (action==PULL && inlet(j) && !c->start && !c->confirm && p->from[j]) {
        c->confirm=CONFIRM_PULL;
        return false;
    } else if (action==SELECT_JACK && (inlet(j) || outlet(j))) {
        if (!c->start) {
            c->start=j;
            c->confirm=0;
            return false;
        }
        if (inlet(j)==inlet(c->start)) return false;
        int in=inlet(j)?j:c->start, out=outlet(j)?j:c->start;
        if (p->from[in]==out) return false;
        if (p->from[in] && c->confirm!=in) {
            c->confirm=in;
            return false;
        }
        if (!patch_set(p,in,out,true)) return false;
    } else return false;
    c->start=c->confirm=0;
    bool changed=false;
    for (int i=1;i<KEY_CV;++i) changed|=before.from[i]!=p->from[i];
    if (!changed) return false;
    if (c->past==PATCH_DEPTH) {
        for (unsigned i=1;i<PATCH_DEPTH;++i) c->history[i-1]=c->history[i];
        --c->past;
    }
    c->history[c->past++]=before;
    c->future=0;
    return true;
}
