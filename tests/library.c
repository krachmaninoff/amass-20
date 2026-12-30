#include "library.h"
#include "controls.h"
#include <assert.h>
#include <limits.h>
#include <string.h>

#ifdef NDEBUG
#error Library checks require assertions
#endif
_Static_assert(FACTORY_COUNT==63 && BANK_SLOTS==16 && KEY_CV==16 && PARAMS==36,
               "Review program, parameter and cable coverage");

static void same_sound(const Sound *a,const Sound *b)
{
    for (int i=0;i<PARAMS;++i) {
        float x=control_get(a,i),y=control_get(b,i);
        assert(!memcmp(&x,&y,sizeof x));
    }
    assert(!memcmp(a->cables.from,b->cables.from,KEY_CV));
}

static bool forbidden(const uint8_t bytes[BANK_BYTES])
{
    (void)bytes;
    assert(0 && "unexpected storage request");
    return false;
}

static void navigation(void)
{
    Library l={0};
    Sound live=initial_sound(),initial=live;
    library_browse(&l,1);
    library_name(&l,1,1);
    assert(!l.index && !l.cursor && !l.name[0] && !library_confirm(&l,&live,forbidden));
    l.dirty=true;
    library_open(&l,false);
    library_browse(&l,-1);
    assert(l.index==LIBRARY_COUNT-1 && !library_confirm(&l,&live,forbidden));
    assert(l.status==LIB_READY && l.dirty);
    library_browse(&l,1);
    assert(l.index==0 && !library_confirm(&l,&live,forbidden));
    assert(l.status==LIB_DISCARD);
    library_browse(&l,INT_MAX);
    library_browse(&l,INT_MIN);
    assert(l.index==LIBRARY_COUNT-1 && l.status==LIB_READY);
    library_browse(&l,2);
    assert(!library_confirm(&l,&live,forbidden) && l.status==LIB_DISCARD);
    library_cancel(&l);
    assert(!l.open && !l.saving && !l.index && l.dirty);
    same_sound(&live,&initial);

    for (unsigned i=0;i<FACTORY_COUNT;++i) {
        Sound expected,prior=live;
        unsigned rack=l.rack;
        assert(factory_load(i,&expected));
        l.dirty=i%2==0;
        library_open(&l,false);
        library_browse(&l,i?1:0);
        library_name(&l,1,1);
        assert(l.index==i && !l.cursor && !l.name[0]);
        assert(l.rack==rack && library_rack(&l,i)==factory_rack(i));
        if (l.dirty) {
            assert(!library_confirm(&l,&live,forbidden) && l.status==LIB_DISCARD);
            same_sound(&live,&prior);
            library_browse(&l,0);
        }
        assert(library_confirm(&l,&live,NULL)==1);
        assert(l.rack==factory_rack(i));
        assert(!l.dirty && !l.open && l.index==i);
        same_sound(&live,&expected);
    }
}

static const Library *observed;
static Bank before;
static uint8_t image[BANK_BYTES];
static unsigned calls;
static bool succeed;

static bool store(const uint8_t bytes[BANK_BYTES])
{
    Bank decoded={0};
    assert(observed->open && observed->saving && observed->dirty);
    assert(!memcmp(&observed->bank,&before,sizeof before));
    assert(bank_decode(&decoded,bytes,BANK_BYTES));
    assert(!strcmp(bank_name(&decoded,observed->index-FACTORY_COUNT),observed->name));
    ++calls;
    if (succeed) memcpy(image,bytes,BANK_BYTES);
    return succeed;
}

static void transactions(void)
{
    Library l={0};
    Sound old=initial_sound(),edit;
    assert(factory_load(8,&edit));
    Sound unchanged=edit;
    assert(bank_put(&l.bank,0,"Keep",&old));
    l.dirty=true;
    library_open(&l,true);
    assert(l.index==FACTORY_COUNT+1 && !strcmp(l.name,"INITIAL"));
    library_name(&l,-1,1);
    assert(l.cursor==14 && !strcmp(l.name,"INITIAL       A"));
    library_name(&l,0,-1);
    assert(!strcmp(l.name,"INITIAL"));
    library_name(&l,1,1);
    library_browse(&l,-2);
    assert(l.index==LIBRARY_COUNT-1 && !strcmp(l.name,"JNITIAL"));
    library_browse(&l,1);
    assert(l.index==FACTORY_COUNT);
    observed=&l;
    before=l.bank;
    calls=0;
    succeed=false;
    assert(!library_confirm(&l,&edit,forbidden) && l.status==LIB_OVERWRITE);
    library_name(&l,0,-1);
    assert(!library_confirm(&l,&edit,forbidden) && l.status==LIB_OVERWRITE);
    library_name(&l,1,0);
    assert(!library_confirm(&l,&edit,forbidden));
    library_browse(&l,BANK_SLOTS);
    assert(!library_confirm(&l,&edit,forbidden));
    assert(!library_confirm(&l,&edit,store) && calls==1);
    assert(l.dirty && l.open && l.saving && l.status==LIB_SAVE_FAILED);
    assert(!memcmp(&l.bank,&before,sizeof before));
    same_sound(&edit,&unchanged);
    assert(!library_confirm(&l,&edit,forbidden) && l.status==LIB_OVERWRITE);
    assert(!library_confirm(&l,&edit,NULL) && l.status==LIB_SAVE_FAILED);
    library_cancel(&l);
    assert(!l.index && !l.open && !l.saving && l.dirty);
    assert(!memcmp(&l.bank,&before,sizeof before));

    library_open(&l,true);
    assert(!library_confirm(&l,&edit,store) && calls==2 && !bank_name(&l.bank,1));
    edit.cables.from[ESP_IN]=FREQ;
    assert(!library_confirm(&l,&edit,forbidden));
    edit=unchanged;
    assert(!library_confirm(&l,NULL,forbidden));
    library_browse(&l,-1);
    succeed=true;
    assert(!library_confirm(&l,&edit,forbidden));
    assert(library_confirm(&l,&edit,store)==2 && calls==3);
    assert(!l.dirty && !l.open && !l.saving && l.index==FACTORY_COUNT);
    same_sound(&edit,&unchanged);
    assert(!strcmp(bank_name(&l.bank,0),"INITIAL"));
    assert(bank_get(&l.bank,0,&old));
    same_sound(&old,&unchanged);

    /* A damaged destination cannot be silently replaced or loaded. */
    l.bank.slot[0][70]^=1;
    before=l.bank;
    old=initial_sound();
    Sound initial=old;
    library_open(&l,false);
    library_seek(&l,FACTORY_COUNT);
    assert(!library_confirm(&l,&old,forbidden) && l.status==LIB_READ_FAILED);
    same_sound(&old,&initial);
    library_open(&l,true);
    assert(!library_confirm(&l,&old,forbidden));
    assert(!library_confirm(&l,&old,forbidden) && l.status==LIB_SAVE_FAILED);
    assert(!memcmp(&l.bank,&before,sizeof before) && !l.dirty);
}

static Sound dense(unsigned n)
{
    Sound s;
    assert(factory_load(n%FACTORY_COUNT,&s));
    s.cents=(float)n-9.25f;
    s.width=-0.0f;
    s.cables=(Patch){0};
    for (unsigned j=1;j<KEY_CV;++j)
        assert(patch_set(&s.cables,j,KEY_CV+(n+j)%(JACK_COUNT-KEY_CV),false));
    return s;
}

static void recall(void)
{
    Library l={0},reboot={0};
    calls=0;
    observed=&l;
    succeed=true;
    for (unsigned i=0;i<BANK_SLOTS;++i) {
        l.dirty=true;
        library_open(&l,true);
        if (i) library_browse(&l,1);
        assert(l.index==FACTORY_COUNT+i);
        library_name(&l,0,i?1:-8); /* INITIAL -> ANITIAL, BNITIAL, ... */
        Sound live=dense(i);
        before=l.bank;
        assert(library_confirm(&l,&live,store)==2 && calls==i+1);
    }
    assert(bank_decode(&reboot.bank,image,BANK_BYTES));
    library_open(&reboot,true);
    assert(reboot.index==FACTORY_COUNT);
    Sound live=initial_sound();
    assert(!library_confirm(&reboot,&live,forbidden) && reboot.status==LIB_OVERWRITE);
    library_cancel(&reboot);
    for (unsigned i=0;i<BANK_SLOTS;++i) {
        Sound expected=dense(i);
        library_open(&reboot,false);
        library_browse(&reboot,i?1:FACTORY_COUNT);
        assert(library_confirm(&reboot,&live,forbidden)==1);
        same_sound(&live,&expected);
        library_open(&reboot,true);
        assert(reboot.name[0]=='A'+(int)i && !strcmp(reboot.name+1,"NITIAL"));
        library_cancel(&reboot);
    }
}

enum { PIXELS=PANEL_SIZE*PANEL_SIZE };
static uint16_t frame[PIXELS+2];

static void editor(void)
{
    Library l={0};
    Sound s=initial_sound();
    assert(bank_put(&l.bank,0,"A",&s));
    library_open(&l,false);
    library_browse(&l,FACTORY_COUNT);
    assert(library_confirm(&l,&s,NULL)==1);
    library_open(&l,true);
    library_name(&l,0,-1);
    assert(!l.name[0] && !library_confirm(&l,&s,forbidden) && l.status==LIB_NEEDS_NAME);
    library_name(&l,INT_MIN,INT_MAX);
    library_name(&l,INT_MAX,INT_MIN);
    assert(l.cursor==14 && l.name[BANK_NAME_MAX]==0);
    library_cancel(&l);
    library_open(&l,true);
    library_name(&l,-1,0);
    bool seen[127]={false};
    for (int i=0;i<95;++i) {
        library_name(&l,0,1);
        int c=l.name[14]?l.name[14]:' ';
        assert(c>=' ' && c<='~' && !seen[c]);
        seen[c]=true;
        library_draw(frame+1,&l);
        /* Last editor cell: every non-space makes a visible mark. */
        bool ink=false;
        for (int y=157;y<171;++y) for (int x=214;x<224;++x)
            if (frame[1+y*240+x]!=frame[1+154*240+214]) ink=true;
        assert(ink==(c!=' '));
    }
    assert(!strcmp(l.name,"A"));
}

/* Also callable from a shared host build to inspect six native frames. */
void library_screens(uint16_t *out)
{
    Library l={0};
    Sound s;
    assert(factory_load(4,&s));
    assert(bank_put(&l.bank,0,"Copper Step #03",&s));
    assert(bank_put(&l.bank,1,"GATE RUN",&s));
    assert(bank_put(&l.bank,14,"Pink room",&s));
    library_open(&l,false);
    library_browse(&l,7);
    library_draw(out,&l);
    assert(library_confirm(&l,&s,NULL)==1);
    l.dirty=true;
    library_open(&l,false);
    library_browse(&l,FACTORY_COUNT-7);
    assert(!library_confirm(&l,&s,NULL));
    library_draw(out+PIXELS,&l);
    library_browse(&l,2);
    library_draw(out+2*PIXELS,&l);
    library_open(&l,true);
    library_name(&l,11,-8);
    library_draw(out+3*PIXELS,&l);
    library_browse(&l,-2);
    assert(!library_confirm(&l,&s,NULL));
    library_draw(out+4*PIXELS,&l);
    assert(!library_confirm(&l,&s,NULL));
    library_draw(out+5*PIXELS,&l);
}

static void raster(void)
{
    static uint16_t shots[6*PIXELS];
    library_screens(shots);
    for (int i=1;i<6;++i) for (int j=0;j<i;++j)
        assert(memcmp(shots+i*PIXELS,shots+j*PIXELS,PIXELS*sizeof *shots));
    Library l={0};
    Sound s=dense(0);
    assert(bank_put(&l.bank,15,"WWWWWWWWWWWWWWW",&s));
    library_open(&l,false);
    for (int i=0;i<LIBRARY_COUNT;++i) {
        Library before_draw;
        memcpy(&before_draw,&l,sizeof l);
        memset(frame,0,sizeof frame);
        library_draw(frame+1,&l);
        assert(!memcmp(&l,&before_draw,sizeof l));
        assert(!frame[0] && !frame[PIXELS+1]);
        for (int p=1;p<=PIXELS;++p) assert(frame[p]);
        library_browse(&l,1);
    }
    /* A 15-character name wraps after ten glyphs, clear of the badge. */
    for (int y=79;y<110;++y) {
        unsigned paper=frame[1+77*240+52];
        assert(frame[1+y*240+44]==paper && frame[1+y*240+170]==paper);
        if (y<93) assert(frame[1+y*240+154]!=paper);
        if (y>=96) assert(frame[1+y*240+94]!=paper);
    }
}

int main(void)
{
    for (unsigned i=0;i<LIBRARY_COUNT;++i) assert(library_index(library_address(i))==i);
    assert(library_index(48)==FACTORY_COUNT && library_index(64)==CLASSIC_COUNT);
    Library l={0};
    Sound live=initial_sound(),preview;
    assert(bank_put(&l.bank,0,"FULL",&(Sound){0})==false);
    Sound full=dense(0);
    assert(bank_put(&l.bank,0,"FULL",&full));
    library_open(&l,false);
    assert(l.count==FACTORY_COUNT+1 && l.order==ORDER_MIX);
    bool seen[LIBRARY_COUNT]={0};
    for (unsigned i=0;i<l.count;++i) {
        assert(!seen[l.index]); seen[l.index]=true;
        library_scroll(&l,1);
    }
    for (unsigned rack=0;rack<RACK_COUNT;++rack) {
        library_engine(&l,1);
        assert(l.count==(rack?1:CLASSIC_COUNT+1));
        for (unsigned j=0;j<l.count;++j) assert(library_rack(&l,l.rows[j])==rack);
    }
    library_filter(&l,0,0);
    assert(!l.engine && l.count==FACTORY_COUNT+1);
    for (unsigned i=1;i<GROUP_COUNT;++i) {
        library_group(&l,1);
        assert(l.group==i && l.count);
        for (unsigned j=0;j<l.count;++j) assert(library_category(l.rows[j])==i);
    }
    assert(l.index==FACTORY_COUNT);
    library_filter(&l,0,0);
    for (unsigned id=1;id<=ORDER_COUNT;++id) {
        library_filter(&l,0,1);
        assert(!l.group && l.count==FACTORY_COUNT+1 && l.index==FACTORY_COUNT);
        assert(l.order==id%ORDER_COUNT && l.rows[l.position]==l.index);
        if (l.order==ORDER_MIX) assert(l.rows[1]==CLASSIC_COUNT);
        if (l.order==ORDER_NUMBER) for (unsigned j=0;j<l.count;++j) assert(l.rows[j]==j);
        if (id==ORDER_SYNTH) for (unsigned j=1;j<l.count;++j)
            assert(library_rack(&l,l.rows[j-1])<=library_rack(&l,l.rows[j]));
    }
    library_group(&l,1); library_scroll(&l,2);
    unsigned picked=l.index;
    library_filter(&l,0,-1);
    assert(l.group==GROUP_BASS && l.order==ORDER_NAME && l.index==picked);
    library_cancel(&l); library_open(&l,false);
    assert(l.index==picked && l.group==GROUP_BASS && l.order==ORDER_NAME);
    library_group(&l,1); library_group(&l,-1); assert(l.index==picked);
    library_filter(&l,0,0); assert(l.index==picked && l.order==ORDER_NAME);
    library_group(&l,-1);
    library_trace(&l,0,true);
    library_isolate(&l);
    assert(l.wiring && l.isolate);
    for (int i=0;i<15;++i) {
        assert(l.wiring && l.route==i && library_preview(&l,&preview));
        assert(library_input(&l,&preview.cables)==i+1);
        same_sound(&preview,&full);
        library_draw(frame+1,&l);
        assert(!frame[0] && !frame[PIXELS+1]);
        library_trace(&l,1,false);
    }
    assert(l.route==0 && !l.dirty && l.origin==0);
    library_browse(&l,1);
    assert(!library_preview(&l,&preview) && !library_confirm(&l,&live,forbidden));
    library_cancel(&l);
    assert(!l.index && !l.isolate && !l.wiring);
    navigation();
    transactions();
    recall();
    editor();
    raster();
    return 0;
}
