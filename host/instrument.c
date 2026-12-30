/* Host only. All entry points are called serially by the event loop.
   No device discovery, MIDI, or microphone permission required. */
#include "midi.h"
#include "controls.h"
#include "library.h"
_Static_assert(PARAMS==36 && KEY_CV==16,"Update the patch exchange schema");

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API
#endif

static Voice voice;
static Voice outgoing;
static unsigned rack_fade;
static Midi keys;
static Cursor cursor;
static float wheel;
static bool momentary;
static int page,focus;
static float scope[216];
static PanelFilter target;
static Library programs;
static bool single_slot;
static bool travel;

API void reset(void)
{
    voice_init(&voice,44100,1978);
    rack_fade=0;
    programs=(Library){0};
    single_slot=false;
    travel=false;
    target=voice.sound.filters;
    midi_init(&keys);
    cursor=(Cursor){.focus=PINK};
    wheel=0;
    momentary=false;
    page=focus=0;
    for (int i=0;i<216;++i) scope[i]=0;
}

API void panic(void)
{
    rack_fade=0;
    /* A gain or trigger patch can hold a drone even after all keys lift.
       Mute performance sources, keep the patch intact, resume on key-down. */
    midi_panic(&keys);
    voice_note(&voice,-1);
    wheel=0;
    momentary=false;
}

API void note(int index,int pitch)
{
    if (midi_key(&keys,(unsigned)index,pitch)) {
        voice_note(&voice,midi_highest(&keys));
        if (rack_fade) voice_note(&outgoing,midi_highest(&keys));
    }
}

static void switch_rack(unsigned id)
{
    if (id!=voice.rack.id) {
        if (!rack_fade) outgoing=voice;
        rack_fade=96;
        voice_rack(&voice,id);
    }
    programs.rack=id;
}

API int choose_rack(unsigned id)
{
    if (id>=RACK_COUNT || programs.open || cursor.start || cursor.confirm) return 0;
    switch_rack(id);
    return 1;
}

API const char *rack_name(unsigned id) { return id<RACK_COUNT?racks[id].name:NULL; }
API unsigned current_rack(void) { return programs.rack; }

API void manual(int position,int pressed)
{
    wheel=position*.05f;
    momentary=pressed!=0;
}

API int analog_settings(int shape,int drive,int drift,int pot)
{
    if ((unsigned)shape>100 || (unsigned)drive>100 || (unsigned)drift>100 || (unsigned)pot>1) return 0;
    voice.analog=(Analog){shape,drive,drift};
    travel=pot!=0;
    return 1;
}

API int analog_status(void)
{
    return (voice.analog.character || voice.analog.drive || voice.analog.drift) | (travel<<1);
}

API int point(int x,int y)
{
    int j=page || programs.open?0:bay_hit(x,y);
    if (j) focus_jack(&cursor,j);
    return j;
}

API void move_focus(int x,int y)
{
    if (programs.open) return;
    focus_jack(&cursor,bay_move(cursor.focus,x,y));
}

API void action(int op)
{
    if (programs.open) return;
    Patch p=voice.sound.cables;
    if (op==5) {
        page=page?0:1;
        operate(&cursor,&p,CANCEL);
    } else if (op==6) cursor.trace=!cursor.trace;
    else if (op==7) {
        target.model=target.model==PANEL_LOADED?PANEL_BUFFERED:PANEL_LOADED;
        programs.dirty=true;
    }
    else if (op==10) {
        voice.analog=(analog_status()&1)?(Analog){0}:(Analog){65,40,55};
    } else if (op==11) travel=!travel;
    else if (op==8 || op==9) {
        page=2+((page<2?(op==8?0:PAGES-1):(page-2+PAGES+(op==8?1:-1)))%PAGES);
        operate(&cursor,&p,CANCEL);
    } else if (!page && operate(&cursor,&p,(enum Action)op)) {
        for (int j=1;j<KEY_CV;++j)
            if (voice.sound.cables.from[j]!=p.from[j]) programs.dirty=true;
        voice_patch(&voice,p);
    }
}

API void turn(int knob,int detents,int fine)
{
    if (programs.open || knob<1 || knob>4) return;
    focus=knob;
    if (page<2) {
        Sound temp=voice.sound;
        temp.filters=target;
        if (control_turn(&temp,HP_FREQ+knob-1,detents,fine!=0,travel)) programs.dirty=true;
        target=temp.filters;
    } else {
        voice.sound.filters.model=target.model;
        int id=4*(page-2)+knob-1;
        if (control_turn(&voice.sound,id,detents,fine!=0,travel)) programs.dirty=true;
        target.model=voice.sound.filters.model;
    }
}

API void intro(uint16_t *pixels,unsigned ms) { startup_draw(pixels,ms); }
API int intro_duration(void) { return STARTUP_TOTAL_MS; }
API int intro_interval(void) { return STARTUP_FRAME_MS; }

API void screen(uint16_t *pixels)
{
    cursor.rack=programs.rack;
    if (programs.open) library_draw(pixels,&programs);
    else if (page>=2) {
        PanelKnob knobs[4];
        voice.sound.filters.model=target.model;
        for (int k=0;k<4;++k) control_readout(&voice.sound,4*(page-2)+k,&knobs[k]);
        PanelMotion motion=voice_motion(&voice);
        PanelSignals signals={0};
        voice_signals(&voice,&signals);
        module_draw(pixels,programs.rack,page-2,knobs,focus,scope,&motion,&signals);
    } else if (page) rack_filter_draw(pixels,programs.rack,&target);
    else bay_draw(pixels,0,0,240,240,&cursor,&voice.sound.cables,voice.gate);
}

API void audio(int16_t *buffer,int length)
{
    PanelFilter *f=&voice.sound.filters;
    for (int i=0;i<length;++i) {
        f->hp_hz+=.01f*(target.hp_hz-f->hp_hz);
        f->lp_hz+=.01f*(target.lp_hz-f->lp_hz);
        f->hp_peak+=.01f*(target.hp_peak-f->hp_peak);
        f->lp_peak+=.01f*(target.lp_peak-f->lp_peak);
        f->model=target.model;
        float sample=voice_sample(&voice,wheel,momentary,0);
        if (rack_fade) {
            float old=voice_sample(&outgoing,wheel,momentary,0);
            sample+=(old-sample)*(rack_fade--/96.f);
        }
        if (i>=length-216) scope[i+216-length]=sample;
        buffer[i]=(int16_t)(sample*21000);
    }
}

/* Persist the knobs' targets, not the instantaneous smoothing trajectory.
   Keep the held-key stack, running voice and cable transition ramps on load. */
static Sound settings(void)
{
    Sound temp=voice.sound;
    temp.filters=target;
    return temp;
}

static bool install(Sound temp,unsigned rack)
{
    if (rack>=RACK_COUNT || !patch_valid(&temp.cables)) return false;
    switch_rack(rack);
    voice_patch(&voice,temp.cables);
    target=temp.filters;
    temp.filters=voice.sound.filters;
    voice.sound=temp;
    cursor=(Cursor){.focus=PINK};
    return true;
}

API int snapshot(float *values,uint8_t *routing,int load)
{
    if (load && programs.open) return 0;
    Sound temp=settings();
    for (int i=0;i<PARAMS;++i) {
        if (load) {
            if (!control_set(&temp,i,values[i])) return 0;
        } else values[i]=control_get(&temp,i);
    }
    for (int i=1;i<KEY_CV;++i) {
        if (load) temp.cables.from[i]=routing[i-1];
        else routing[i-1]=temp.cables.from[i];
    }
    if (load) {
        if (!install(temp,(unsigned)(load-1))) return 0;
        programs.index=0;
        programs.dirty=false;
        single_slot=true;
    }
    return 1;
}

/* ctypes bridge: keep the controller, validation and native screen in C. */
API int desk_bytes(void) { return BANK_BYTES; }
API int desk_decode(const uint8_t *data,size_t length)
{
    return !programs.open && bank_decode(&programs.bank,data,length);
}
API int desk_mode(void) { return programs.open?(programs.saving?2:1):0; }
API int desk_dirty(void) { return programs.dirty; }
API const char *desk_name(void)
{
    if (single_slot) return "user.am20";
    unsigned i=programs.open?programs.origin:programs.index;
    return i<FACTORY_COUNT?factory_name(i):bank_name(&programs.bank,i-FACTORY_COUNT);
}
API void desk_open(int save)
{
    if (programs.saving) return;
    operate(&cursor,&voice.sound.cables,CANCEL);
    library_open(&programs,save!=0);
    if (save && single_slot) {
        static const char name[BANK_NAME_MAX+1]="USER";
        for (unsigned i=0;i<sizeof name;++i) programs.name[i]=name[i];
    }
}
API void desk_browse(int delta) { library_scroll(&programs,delta); }
API void desk_tab(void) { library_tab(&programs); }
API int desk_synths(void) { return programs.open && programs.synths; }
API void desk_filter(int delta) { library_filter(&programs,0,delta); }
API void desk_engine(int delta) { library_engine(&programs,delta); }
API void desk_all(void) { library_filter(&programs,0,0); }
API void desk_group(int delta) { library_group(&programs,delta); }
API void desk_trace(int delta) { library_trace(&programs,delta,delta==0); }
API void desk_isolate(void) { library_isolate(&programs); }
API void desk_edit(int position,int delta) { library_name(&programs,position,delta); }
API void desk_cancel(void) { library_cancel(&programs); }
API void desk_disarm(void) { programs.status=LIB_READY; }
API int desk_confirm(bool (*persist)(const uint8_t bytes[BANK_BYTES]))
{
    Sound temp=settings();
    int result=library_confirm(&programs,&temp,persist);
    if (result==1) {
        page=0;
        install(temp,programs.rack); /* validated by factory_load or bank_get */
        int input=library_input(&programs,&temp.cables);
        if (input) focus_jack(&cursor,input);
    }
    if (result==3) {
        switch_rack(programs.rack);
        page=0;
        cursor.view=PATCH_GRID;
    } else if (result) single_slot=false;
    return result;
}
