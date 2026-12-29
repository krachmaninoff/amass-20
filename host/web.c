/* One instance per tab. Browser owns the event loop and downloads; buffers
   are borrowed views into this module, never a path or a device handle. */
#include "instrument.c"
static uint16_t frame[240*240];
static int16_t samples[2048];
static uint8_t exchange[BANK_BYTES];
static char title[BANK_NAME_MAX+1];
static PanelKnob readout;
static Bank transfer;
static uint8_t mapping[PARAMS];
static int lesson=-1;

void web_init(int hz)
{
    reset();
    lesson=-1;
    for (int i=0;i<PARAMS;++i) mapping[i]=0;
    if (hz>=16000 && hz<=96000) voice_init(&voice,hz,1978);
}
const uint16_t *web_view(void)
{
    cursor.rack=programs.rack;
    if (lesson>=0 && programs.open) recipe_draw(frame,lesson,programs.status==LIB_DISCARD);
    else if (!programs.open && !page && cursor.view) {
        PanelSignals signals={0};
        voice_signals(&voice,&signals);
        inspect_draw(frame,&cursor,&voice.sound.cables,&signals);
    } else screen(frame);
    return frame;
}
int web_mode(int delta)
{
    if (!programs.open && !page) cursor.view=(cursor.view+PATCH_VIEWS+delta%PATCH_VIEWS)%PATCH_VIEWS;
    return cursor.view;
}
int web_recipe(int delta)
{
    if (desk_mode()!=1 || delta==-100) lesson=-1;
    else if (delta) {
        if (lesson<0) lesson=0;
        lesson=(lesson+RECIPE_COUNT+delta%RECIPE_COUNT)%RECIPE_COUNT;
        desk_disarm();
    }
    return lesson;
}
const uint16_t *web_intro(unsigned ms) { intro(frame,ms); return frame; }
int web_model(void) { return target.model; }
const int16_t *web_audio(unsigned n)
{
    if (n>2048) return NULL;
    audio(samples,(int)n);
    return samples;
}
uint8_t *web_bytes(void) { return exchange; }
char *web_title(void) { return title; }
int web_backup(void) { return bank_encode(&programs.bank,exchange); }
int web_patch(unsigned size)
{
    Sound s=settings();
    uint8_t *record=transfer.slot[0]+BANK_NAME_MAX+1;
    if (!size) {
        if (!bank_put_rack(&transfer,0,"EXPORT",&s,programs.rack)) return 0;
        for (int i=0;i<BANK_RECORD_BYTES;++i) exchange[i]=record[i];
        return BANK_RECORD_BYTES;
    }
    if (size!=BANK_RECORD_BYTES) return 0;
    transfer.slot[0][0]='X';
    for (int i=0;i<BANK_RECORD_BYTES;++i) record[i]=exchange[i];
    if (!bank_get(&transfer,0,&s) || !install(s,bank_rack(&transfer,0))) return 0;
    programs.dirty=true;
    return 1;
}
int web_restore(unsigned size)
{
    return size==BANK_BYTES && desk_decode(exchange,size);
}
int web_save(unsigned slot,unsigned length)
{
    if (slot>=BANK_SLOTS || !length || length>BANK_NAME_MAX) return 0;
    for (unsigned i=0;i<length;++i) if (title[i]<32 || title[i]>126) return 0;
    title[length]=0;
    Sound s=settings();
    if (!bank_put_rack(&programs.bank,slot,title,&s,programs.rack)) return 0;
    programs.index=FACTORY_COUNT+slot;
    programs.dirty=false;
    return 1;
}
unsigned web_factories(void) { return FACTORY_COUNT; }
unsigned web_preset_rack(unsigned id) { return library_rack(&programs,id); }
const char *web_name(unsigned id)
{
    if (id>=LIBRARY_COUNT) return NULL;
    return id<FACTORY_COUNT?factory_name(id):bank_name(&programs.bank,id-FACTORY_COUNT);
}
int web_load(unsigned id)
{
    if (!web_name(id)) return 0;
    Sound s;
    if (!(id<FACTORY_COUNT?factory_load(id,&s):bank_get(&programs.bank,id-FACTORY_COUNT,&s)) || !install(s,web_preset_rack(id))) return 0;
    programs.index=id;
    programs.dirty=false;
    page=0;
    int input=library_input(&programs,&s.cables);
    if (input) focus_jack(&cursor,input);
    return 1;
}
void web_page(unsigned view)
{
    if (view>=PAGES+2) return;
    operate(&cursor,&voice.sound.cables,CANCEL);
    cursor.view=PATCH_GRID;
    page=(int)view;
}
const char *web_page_name(unsigned view)
{
    return !view?"PATCH FIELD":view==1?"FILTERS":view<PAGES+2?pages[view-2]:NULL;
}
const char *web_knob(unsigned k,int value)
{
    if (k>=4) return NULL;
    Sound s=settings();
    control_readout(&s,(page<2?HP_FREQ:(page-2)*4)+k,&readout);
    return value?readout.value:readout.name;
}
float web_knob_position(unsigned k)
{
    return web_knob(k,0) ? readout.position : 0;
}
int web_midi(unsigned status,unsigned d1,unsigned d2,int learn)
{
    if (status<128 || status>191 || d1>127 || d2>127 || (status>>4)==10) return 0;
    uint32_t packet=(status>>4)|(status<<8)|(d1<<16)|(d2<<24);
    MidiEvent ev=midi_packet(&keys,MIDI_USB_DEVICE,packet,0);
    if (!ev.status) return 0;
    if (status<176 || d1==64 || d1>=120) {
        voice_note(&voice,midi_highest(&keys));
        return status>>4==9 && d2?1:2;
    }
    if (!((d1>=16 && d1<=31) || (d1>=75 && d1<=79) || (d1>=81 && d1<=83) || (d1>=85 && d1<=90))) return 0;
    if (learn>=0 && learn<4) {
        for (int i=0;i<PARAMS;++i) if (mapping[i]==d1) mapping[i]=0;
        mapping[(page<2?HP_FREQ:(page-2)*4)+learn]=d1;
        return 3;
    }
    for (int i=0;i<PARAMS;++i) if (mapping[i]==d1) {
        Sound s=settings();
        if (!control_cc(&s,i,d2)) return 0;
        target=s.filters;
        s.filters=voice.sound.filters;
        voice.sound=s;
        programs.dirty=true;
        return 4;
    }
    return 0;
}
const char *web_tag(unsigned id) { return id && id<JACK_COUNT?rack_tag(programs.rack,id):NULL; }
const uint16_t *web_rack_card(unsigned id)
{
    if (id>=RACK_COUNT) return NULL;
    rack_picker_draw(frame,id,programs.rack);
    return frame;
}
const char *web_rack_tip(void) { return racks[programs.rack].tip; }
unsigned web_from(int id) { return inlet(id)?voice.sound.cables.from[id]:0; }
int web_confirm(void) { return cursor.confirm; }
int web_pending(void) { return cursor.start || cursor.confirm; }
int web_index(void) { return programs.index; }
int web_wiring(void) { return programs.wiring; }
int web_focus(void) { return cursor.focus; }
void web_step(int delta)
{
    if (cursor.start || page || programs.open || !delta) return;
    patch_step(&cursor,&voice.sound.cables,delta);
}
static bool memory_save(const uint8_t *data)
{
    return bank_decode(&transfer,data,BANK_BYTES);
}
int web_accept(void)
{
    if (lesson<0 || desk_mode()!=1) return desk_confirm(memory_save);
    const Recipe *r=&recipes[lesson];
    if (!programs.count || programs.index!=(unsigned)r->program) library_seek(&programs,r->program);
    int result=desk_confirm(memory_save);
    if (result==1) { focus_jack(&cursor,r->focus); lesson=-1; }
    return result;
}
void web_pull(int id)
{
    if (!inlet(id)) return;
    action(CANCEL);
    focus_jack(&cursor,id);
    action(PULL);
}
int web_pair(int a,int b)
{
    if (page || !((inlet(a) && outlet(b)) || (inlet(b) && outlet(a)))) return 0;
    int in=inlet(a)?a:b,out=outlet(a)?a:b;
    if (web_from(in)==(unsigned)out) return 1;
    action(CANCEL);
    focus_jack(&cursor,a); action(SELECT_JACK);
    focus_jack(&cursor,b); action(SELECT_JACK);
    return cursor.confirm?2:web_from(in)==(unsigned)out;
}
