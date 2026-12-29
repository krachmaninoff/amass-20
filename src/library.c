#include "library.h"

/* Common capitals clockwise and digits counterclockwise from a blank.
   Include every printable bank character so imported names remain editable. */
static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ-+./_"
    "abcdefghijklmnopqrstuvwxyz!\"#$%&'()*,;:<=>?@[\\]^`{|}~0123456789";
_Static_assert(sizeof alphabet == 96, "printable ASCII");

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

void library_open(Library *l, bool save)
{
    if (!l) return;
    if (l->index >= LIBRARY_COUNT) l->index = 0;
    if (!l->open) l->origin = l->index;
    l->open = true;
    l->wiring=l->isolate=false;
    l->route=0;
    l->status = LIB_READY;
    if (l->saving == save) return;
    l->saving = save;
    if (!save) return;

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
    l->route=0;
    l->status = LIB_READY;
}

/* Preserve the original teaching programs' order. ALGO jumps to the first
   program of a contiguous collection; PRESET always steps individual sounds. */
void library_group(Library *l,int delta)
{
    static const unsigned first[]={0,17,29,37,44,46,CLASSIC_COUNT,FACTORY_COUNT};
    if (!l || !l->open || l->saving || !delta) return;
    unsigned g=0;
    while (g+1<sizeof first/sizeof *first && l->index>=first[g+1]) ++g;
    unsigned to=first[turn(g,delta,sizeof first/sizeof *first)];
    library_browse(l,(int)to-(int)l->index);
}

bool library_preview(const Library *l,Sound *out)
{
    if (!l || !l->open || l->saving || !out) return false;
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

void library_isolate(Library *l)
{
    if (!l || !l->open || l->saving) return;
    Sound s;
    if (!library_preview(l,&s) || !library_input(l,&s.cables)) return;
    l->isolate=!l->wiring || !l->isolate;
    l->wiring=true;
    l->status=LIB_READY;
}

void library_trace(Library *l,int delta,bool toggle)
{
    if (!l || !l->open || l->saving) return;
    if (toggle) {
        l->wiring=!l->wiring;
        l->isolate=false;
    }
    if (delta || toggle) l->status=LIB_READY;
    if (!delta) return;
    Sound s;
    if (!library_preview(l,&s)) return;
    int n=0;
    for (int j=1;j<KEY_CV;++j) n+=s.cables.from[j]!=0;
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
    l->index = l->origin;
    l->open = l->saving = l->wiring = l->isolate = false;
    l->status = LIB_READY;
}

int library_confirm(Library *l, Sound *sound, bool (*persist)(const uint8_t bytes[BANK_BYTES]))
{
    if (!l || !l->open || !sound || l->index >= LIBRARY_COUNT) return 0;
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
    l->dirty = l->open = l->saving = l->wiring = l->isolate = false;
    l->status = LIB_READY;
    return result;
}
