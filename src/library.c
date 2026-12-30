#include "library.h"

/* Common capitals clockwise and digits counterclockwise from a blank.
   Include every printable bank character so imported names remain editable. */
static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ-+./_"
    "abcdefghijklmnopqrstuvwxyz!\"#$%&'()*,;:<=>?@[\\]^`{|}~0123456789";
_Static_assert(sizeof alphabet == 96, "printable ASCII");

/* Keep reciprocal arithmetic away from table loads on pi32v2. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static unsigned turn(unsigned at, int delta, int count)
{
    return ((int)at + count + delta % count) % count;
}

unsigned library_address(unsigned index)
{
    if (index>=LIBRARY_COUNT) return LIBRARY_COUNT;
    if (index<CLASSIC_COUNT) return index;
    return index<FACTORY_COUNT?index+BANK_SLOTS:CLASSIC_COUNT+index-FACTORY_COUNT;
}

unsigned library_index(unsigned address)
{
    if (address>=LIBRARY_COUNT) return LIBRARY_COUNT;
    if (address<CLASSIC_COUNT) return address;
    return address<CLASSIC_COUNT+BANK_SLOTS?address-CLASSIC_COUNT+FACTORY_COUNT:address-BANK_SLOTS;
}

unsigned library_rack(const Library *l,unsigned index)
{
    if (!l || index>=LIBRARY_COUNT) return RACK_COUNT;
    return index<FACTORY_COUNT?factory_rack(index):bank_rack(&l->bank,index-FACTORY_COUNT);
}

const char *const group_names[GROUP_COUNT]={"ALL","BASS","LEAD","KEYS","PAD","PERC","FX","DEMO","USER"};

unsigned library_category(unsigned index)
{
    static const uint8_t alternate[]={GROUP_LEAD,GROUP_FX,GROUP_LEAD,GROUP_BASS,GROUP_KEYS,
        GROUP_PERC,GROUP_KEYS,GROUP_LEAD,GROUP_LEAD,GROUP_PERC,GROUP_LEAD,GROUP_FX,
        GROUP_KEYS,GROUP_PERC,GROUP_PAD};
    _Static_assert(sizeof alternate==FACTORY_COUNT-CLASSIC_COUNT,"Classify the new sounds");
    if (index>=FACTORY_COUNT) return GROUP_USER;
    if (index>=CLASSIC_COUNT) return alternate[index-CLASSIC_COUNT];
    const char *name=factory_category(index);
    for (unsigned g=1;g<GROUP_USER;++g) {
        unsigned i=0;
        while (name[i] && group_names[g][i]==name[i]) ++i;
        if (!name[i] && !group_names[g][i]) return g;
    }
    return GROUP_ALL;
}

/* Deterministic listening order: alternate circuits and sound families
   interspersed with classic programs. Rotate back one step for user slots. */
static const uint8_t mixed[]={
    0,48,1,2,3,49,4,7,8,51,5,6,9,50,10,11,12,52,13,14,15,53,16,17,29,54,37,44,18,55,30,38,
    46,56,19,31,39,57,45,20,32,58,40,47,21,59,33,41,22,60,34,42,23,61,35,43,24,62,36,25,26,27,28
};
_Static_assert(sizeof mixed==FACTORY_COUNT,"Review mixed program order");

unsigned library_order(unsigned pos) { return pos<FACTORY_COUNT?mixed[pos]:pos; }

static int upper(int c) { return c>='a' && c<='z'?c-32:c; }

static bool after(const Library *l,unsigned a,unsigned b)
{
    if (l->order==ORDER_SYNTH) return library_rack(l,a)>library_rack(l,b);
    const char *x=a<FACTORY_COUNT?factory_name(a):bank_name(&l->bank,a-FACTORY_COUNT);
    const char *y=b<FACTORY_COUNT?factory_name(b):bank_name(&l->bank,b-FACTORY_COUNT);
    for (int i=0;i<BANK_NAME_MAX;++i) {
        int d=upper(x[i])-upper(y[i]);
        if (d || !x[i]) return d>0;
    }
    return false;
}

static void inventory(Library *l)
{
    l->position=l->count=0;
    for (unsigned i=0;i<LIBRARY_COUNT;++i) {
        unsigned id=l->order==ORDER_MIX?library_order(i):i;
        if (l->group && library_category(id)!=l->group) continue;
        unsigned rack=library_rack(l,id);
        if (rack>=RACK_COUNT || (l->engine && l->engine!=rack+1)) continue;
        unsigned at=l->count++;
        if (l->order==ORDER_NAME || (l->order==ORDER_SYNTH && id>=FACTORY_COUNT))
            while (at && after(l,l->rows[at-1],id)) {
                l->rows[at]=l->rows[at-1]; --at;
            }
        l->rows[at]=(uint8_t)id;
    }
    for (unsigned i=0;i<l->count;++i)
        if (l->rows[i]==l->index) {
            l->position=i; break;
        }
    if (l->count) l->index=l->rows[l->position];
    l->status=LIB_READY;
}

void library_filter(Library *l,int category,int sort)
{
    if (!l || !l->open || l->saving || l->synths) return;
    unsigned previous=l->index;
    if (l->count && !l->engine) l->bookmark[l->group]=1+l->index;
    if (sort) l->order=turn(l->order,sort,ORDER_COUNT);
    if (category) {
        l->engine=0;
        l->group=turn(l->group,category,GROUP_COUNT);
        if (l->bookmark[l->group]) l->index=l->bookmark[l->group]-1;
    } else if (!sort) l->group=l->engine=0;
    inventory(l);
    if (previous!=l->index) l->route=0;
    if (!l->count) l->wiring=l->isolate=false;
}

void library_engine(Library *l,int delta)
{
    if (!l || !delta || !l->open || l->saving || l->synths) return;
    if (l->group && l->count) l->bookmark[l->group]=1+l->index;
    l->group=GROUP_ALL;
    l->engine=turn(l->engine,delta,RACK_COUNT+1);
    unsigned previous=l->index;
    inventory(l);
    if (previous!=l->index) { l->route=0; l->isolate=false; }
}

void library_tab(Library *l)
{
    if (!l || !l->open || l->saving) return;
    l->synths=!l->synths;
    unsigned rack=l->count?library_rack(l,l->index):RACK_COUNT;
    l->choice=rack<RACK_COUNT?rack:l->rack;
    l->status=LIB_READY;
    l->wiring=l->isolate=false;
}

void library_scroll(Library *l,int delta)
{
    if (!l || !l->open || !delta) return;
    if (l->saving) { library_browse(l,delta); return; }
    if (l->synths) { l->choice=turn(l->choice,delta,RACK_COUNT); return; }
    if (!l->count) return;
    l->position=turn(l->position,delta,l->count);
    l->index=l->rows[l->position];
    l->route=0;
    l->status=LIB_READY;
}

void library_seek(Library *l,unsigned index)
{
    if (!l || !l->open || l->saving || index>=LIBRARY_COUNT) return;
    l->index=index;
    l->synths=false;
    l->engine=0;
    l->group=GROUP_ALL;
    l->route=0;
    l->wiring=l->isolate=false;
    inventory(l);
    /* Empty addresses from MIDI must not fall through to Initial. */
    if (l->index!=index) { l->index=index; l->count=0; }
}

void library_open(Library *l, bool save)
{
    if (!l) return;
    if (l->index >= LIBRARY_COUNT) l->index = 0;
    if (!l->open) {
        l->origin=l->index;
        if (!save && l->resume && l->resume_origin==l->index) l->index=l->resume-1;
        else if (!save && l->group && library_category(l->index)!=l->group) l->group=GROUP_ALL;
    }
    else if (!l->saving && (l->synths || !l->count)) l->index=l->origin;
    l->open = true;
    l->wiring=l->isolate=false;
    l->route=0;
    l->status = LIB_READY;
    l->synths=false;
    if (!save) {
        l->saving=false;
        if (l->engine && library_rack(l,l->index)+1!=l->engine) l->engine=0;
        inventory(l);
        return;
    }
    if (l->saving == save) return;
    l->saving = save;

    /* A copy takes its name from the playing sound, not the destination. */
    const char *src = l->origin < FACTORY_COUNT ? factory_name(l->origin) :
                      bank_name(&l->bank, l->origin - FACTORY_COUNT);
    if (!src) src = "UNTITLED";
    l->cursor = 0;
    unsigned n = 0;
    for (; n < BANK_NAME_MAX && src[n]; ++n) l->name[n] = src[n];
    for (; n <= BANK_NAME_MAX; ++n) l->name[n] = 0;

    /* Respect a highlighted user slot. From ROM prefer an empty slot. */
    if (l->index < FACTORY_COUNT) {
        unsigned slot = 0;
        while (slot < BANK_SLOTS && bank_name(&l->bank, slot)) ++slot;
        l->index = FACTORY_COUNT + (slot == BANK_SLOTS ? 0 : slot);
    }
}

void library_browse(Library *l, int delta)
{
    if (!l || !l->open || !delta || l->index >= LIBRARY_COUNT) return;
    unsigned first = l->saving ? FACTORY_COUNT : 0;
    if (l->index < first) return;
    l->index = first + turn(l->index - first, delta, LIBRARY_COUNT - first);
    if (!l->saving) { library_seek(l,l->index); return; }
    l->route=0;
    l->status = LIB_READY;
}

void library_group(Library *l,int delta)
{
    if (delta) library_filter(l,delta,0);
}

bool library_preview(const Library *l,Sound *out)
{
    if (!l || !l->open || l->saving || l->synths || (!l->count && l->group) || !out) return false;
    return l->index<FACTORY_COUNT ? factory_load(l->index,out) :
           bank_get(&l->bank,l->index-FACTORY_COUNT,out);
}

int library_input(const Library *l,const Patch *patch)
{
    int rank=0;
    for (int j=1;j<KEY_CV;++j)
        if (patch->from[j] && rank++==l->route) return j;
    return NORMAL;
}

int library_routes(const Patch *patch)
{
    int n=0;
    for (int j=1;j<KEY_CV;++j) n+=patch->from[j]!=0;
    return n;
}

void library_isolate(Library *l)
{
    if (!l || !l->open || l->saving || l->synths || !l->count) return;
    Sound s;
    if (!library_preview(l,&s) || !library_input(l,&s.cables)) return;
    if (library_routes(&s.cables)<2) { l->wiring=true; l->isolate=false; return; }
    l->isolate=!l->wiring || !l->isolate;
    l->wiring=true;
    l->status=LIB_READY;
}

void library_trace(Library *l,int delta,bool toggle)
{
    if (!l || !l->open || l->saving || l->synths || !l->count) return;
    if (toggle) {
        l->wiring=!l->wiring;
        l->isolate=false;
    }
    if (delta || toggle) l->status=LIB_READY;
    if (!delta) return;
    Sound s;
    if (!library_preview(l,&s)) return;
    int n=library_routes(&s.cables);
    if (n) l->route=(int)turn((unsigned)l->route,delta,n);
}

void library_name(Library *l, int cursor_delta, int char_delta)
{
    if (!l || !l->open || !l->saving || (!cursor_delta && !char_delta)) return;
    l->status = LIB_READY;
    l->cursor = turn(l->cursor, cursor_delta, BANK_NAME_MAX);
    if (!char_delta) return;

    unsigned i = 0;
    while (alphabet[i] && alphabet[i] != l->name[l->cursor]) ++i;
    /* The terminating NUL wraps to the initial space. Fill skipped columns
       with real spaces, but don't store the unused tail of the editor. */
    for (unsigned j = 0; j < l->cursor; ++j)
        if (!l->name[j]) l->name[j] = ' ';
    l->name[l->cursor] = alphabet[turn(i, char_delta, sizeof alphabet - 1)];
    for (int j = BANK_NAME_MAX - 1; j >= 0; --j) {
        if (l->name[j] && l->name[j] != ' ') break;
        l->name[j] = 0;
    }
}

void library_cancel(Library *l)
{
    if (!l || !l->open) return;
    if (!l->saving && l->count && l->status==LIB_READY) {
        l->resume=1+l->index;
        l->resume_origin=l->origin;
    }
    l->index = l->origin;
    l->open = l->saving = l->wiring = l->isolate = l->synths = false;
    l->status = LIB_READY;
}

int library_confirm(Library *l, Sound *sound, bool (*persist)(const uint8_t bytes[BANK_BYTES]))
{
    if (!l || !l->open || !sound || l->index >= LIBRARY_COUNT) return 0;
    if (l->synths) {
        if (l->choice>=RACK_COUNT || l->saving) return 0;
        l->rack=l->choice;
        library_cancel(l);
        return 3;
    }
    if (!l->saving && !l->count && l->group) return 0;
    bool user = l->index >= FACTORY_COUNT;
    unsigned slot = user ? l->index - FACTORY_COUNT : 0;
    bool occupied = user && bank_name(&l->bank, slot);
    if (l->saving) {
        if (!user) return 0;
        if (!l->name[0]) {
            l->status = LIB_NEEDS_NAME;
            return 0;
        }
        if (occupied && l->status != LIB_OVERWRITE) {
            l->status = LIB_OVERWRITE;
            return 0;
        }
        /* Don't publish a tentative edit, even during the callback. Check
           the original too: damaged data must never look like free space. */
        static Bank candidate;
        static uint8_t bytes[BANK_BYTES];
        candidate = l->bank;
        if (!persist || !bank_encode(&candidate, bytes) ||
            !bank_put_rack(&candidate, slot, l->name, sound,l->rack) ||
            !bank_encode(&candidate, bytes) || !persist(bytes)) {
            l->status = LIB_SAVE_FAILED;
            return 0;
        }
        l->bank = candidate;
    } else {
        if (user && !occupied) return 0;
        if (l->dirty && l->status != LIB_DISCARD) {
            l->status = LIB_DISCARD;
            return 0;
        }
        if (!(user ? bank_get(&l->bank, slot, sound) : factory_load(l->index, sound))) {
            l->status = LIB_READ_FAILED;
            return 0;
        }
        l->rack=library_rack(l,l->index);
    }
    int result = l->saving ? 2 : 1;
    l->resume=0;
    l->dirty = l->open = l->saving = l->wiring = l->isolate = false;
    l->status = LIB_READY;
    return result;
}
