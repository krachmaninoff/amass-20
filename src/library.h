#ifndef AMASS20_LIBRARY_H
#define AMASS20_LIBRARY_H

#include "bank.h"
#include "factory.h"

enum { LIBRARY_COUNT = FACTORY_COUNT + BANK_SLOTS };
enum SoundGroup { GROUP_ALL, GROUP_BASS, GROUP_LEAD, GROUP_KEYS, GROUP_PAD,
                  GROUP_PERC, GROUP_FX, GROUP_DEMO, GROUP_USER, GROUP_COUNT };
extern const char *const group_names[GROUP_COUNT];
enum { ORDER_MIX, ORDER_NUMBER, ORDER_SYNTH, ORDER_NAME, ORDER_COUNT };
typedef enum {
    LIB_READY, LIB_DISCARD, LIB_OVERWRITE, LIB_SAVE_FAILED, LIB_READ_FAILED, LIB_NEEDS_NAME
} LibraryStatus;

/* Zero-init once; bank_decode into bank before use. One UI owner. Set dirty
   on sound edits. index is the current program (highlight while open):
   factories first, then FACTORY_COUNT + zero-based user slot. */
typedef struct {
    Bank bank;
    bool dirty, open, saving, wiring, isolate;
    int route;
    unsigned index;
    unsigned origin, cursor;
    char name[BANK_NAME_MAX+1];
    LibraryStatus status;
    unsigned rack; /* Render wiring using the active instrument's legends. */
    /* Browse order is independent of stored IDs, MIDI and boot addresses. */
    uint8_t rows[LIBRARY_COUNT], count, position, group, order, choice, engine;
    uint8_t bookmark[GROUP_COUNT], resume, resume_origin;
    bool synths;
} Library;

void library_open(Library *l, bool save);
unsigned library_rack(const Library *l,unsigned index);
/* Stable program numbers: 0..47 classic, 48..63 user, 64..78 rack. */
unsigned library_address(unsigned index);
unsigned library_index(unsigned address);
void library_browse(Library *l, int delta);
unsigned library_category(unsigned index);
unsigned library_order(unsigned pos);
void library_scroll(Library *l,int delta);
void library_filter(Library *l,int category,int sort);
void library_engine(Library *l,int delta);
void library_tab(Library *l);
void library_seek(Library *l,unsigned index);
void library_group(Library *l,int delta);
void library_trace(Library *l,int delta,bool toggle);
void library_isolate(Library *l);
/* Selected destination, in the same order as the route counter. Zero if absent. */
int library_input(const Library *l,const Patch *patch);
int library_routes(const Patch *patch);
bool library_preview(const Library *l,Sound *out);
void library_name(Library *l, int cursor_delta, int char_delta);
void library_cancel(Library *l);

/* One SEL edge. 0: pending/no change; 1: sound loaded; 2: saved; 3: synth only.
   Synchronous, non-reentrant. persist borrows bytes for this call only;
   return true only after durable verification. Never run on the audio path. */
int library_confirm(Library *l, Sound *sound, bool (*persist)(const uint8_t bytes[BANK_BYTES]));
void library_draw(uint16_t *pixels, const Library *l); /* 240x240 native RGB565 */

#endif
