#include "bank.h"
#include "controls.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error Bank checks require assertions
#endif

/* Independent fixture: tools/records.py format '<4sB36f15B' + '<I' zlib.crc32. */
static const uint8_t golden[]=
    "\x41\x4d\x32\x30\x01\x00\x00\x80\x3f\x00\x00\x00\x40\x00\x00\x40"
    "\x3f\xec\x51\x38\x3f\x00\x00\x40\x40\x00\x00\x00\x00\xae\x47\x61"
    "\xbd\x33\x33\xb3\x3e\x00\x00\x48\xc1\xcd\xcc\xcc\x3d\xcd\xcc\x4c"
    "\x3e\x9a\x99\x99\x3e\xcd\xcc\xcc\x3e\x00\x00\x00\x3f\x9a\x99\x19"
    "\x3f\x33\x33\x33\x3f\x00\x00\x80\x3f\x00\x00\x00\x40\x00\x00\x40"
    "\x40\x00\x00\xa0\x41\x00\x00\xa0\x40\x00\x00\xc0\x40\x0a\xd7\x23"
    "\x3f\x00\x00\x00\x41\x00\x00\x80\x40\x00\x00\x00\x3f\x00\x00\x00"
    "\x40\x0a\xd7\xa3\x3d\x00\x00\x8c\x42\x00\x00\xc8\x44\x00\x00\xa0"
    "\x3f\x00\x00\x80\x3f\x00\x00\x82\x42\x9a\x99\x19\x3e\x00\x40\x03"
    "\x45\x8f\xc2\xf5\x3e\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a"
    "\x1b\x1c\x1d\x1e\x8a\x7f\xfe\x41";
_Static_assert(sizeof golden-1==168 && BANK_BYTES==2956 && BANK_SLOTS==16,"v1 fixture");

static Sound fixture(void)
{
    Sound s={.wave1=1,.range1=2,.width=.75f,.mix1=.72f,.wave2=3,.range2=0,
        .interval=-.055f,.mix2=.35f,.cents=-12.5f,.glide=.1f,.pitch_mg=.2f,
        .pitch_eg=.3f,.hp_mg=.4f,.hp_eg=.5f,.lp_mg=.6f,.lp_eg=.7f,
        .delay=1,.attack1=2,.release1=3,.hold=20,.attack2=5,.decay=6,
        .sustain=.64f,.release2=8,.mg_hz=4,.shape=.5f,.gain=2,.threshold=.08f,
        .low_cut=70,.high_cut=1600,.cv_adjust=1.25f,
        .filters={65,.15f,2100,.48f,PANEL_BUFFERED,3}};
    for (int j=1;j<KEY_CV;++j) s.cables.from[j]=(uint8_t)(15+j);
    return s;
}

static void same_sound(const Sound *a, const Sound *b)
{
    for (int id=0;id<PARAMS;++id) {
        float x=control_get(a,id), y=control_get(b,id);
        assert(!memcmp(&x,&y,sizeof x));
    }
    assert(!memcmp(a->cables.from,b->cables.from,KEY_CV));
}

static void slots(void)
{
    Bank b={0}, restored={0};
    Sound got=fixture(), expected=got;
    uint8_t bytes[BANK_BYTES+2]={0x55}, again[BANK_BYTES];
    bytes[BANK_BYTES+1]=0xaa;
    uint8_t *wire=bytes+1;
    assert(bank_encode(&b,wire));
    assert(bank_put(&restored,0,"Overwrite",&got));
    assert(bank_decode(&restored,wire,BANK_BYTES));
    for (unsigned i=0;i<16;++i) {
        assert(!bank_name(&restored,i) && !bank_get(&restored,i,&got));
        same_sound(&got,&expected);
        Sound s=initial_sound();
        s.cents=(float)i-8;
        s.width=-0.0f;
        for (int j=1;j<KEY_CV;++j) s.cables.from[j]=(uint8_t)(AUDIO_OUT-i);
        char name[]="Slot A";
        name[5]+=(char)i;
        assert(bank_put(&b,i,name,&s));
    }
    assert(bank_put(&b,15,"!1234567890123~",&expected));
    assert(bank_put(&b,15,bank_name(&b,15),&expected));
    assert(bank_encode(&b,wire));
    assert(bytes[0]==0x55 && bytes[BANK_BYTES+1]==0xaa);
    assert(!memcmp(wire,"AMBK\x01\x10\x8c\x0b",8));
    assert(!memcmp(wire+8+15*184+16,golden,168));
    assert(bank_decode(&restored,wire,BANK_BYTES));
    assert(bank_encode(&restored,again) && !memcmp(wire,again,BANK_BYTES));
    for (unsigned i=0;i<15;++i) {
        assert(bank_get(&restored,i,&got));
        assert(bank_name(&restored,i)[5]=='A'+(int)i && got.cents==(float)i-8);
        assert(signbit(got.width));
        for (int j=1;j<KEY_CV;++j) assert(got.cables.from[j]==AUDIO_OUT-i);
    }
    assert(!strcmp(bank_name(&restored,15),"!1234567890123~"));
    assert(bank_get(&restored,15,&got) && !got.filters.focus);
    same_sound(&got,&expected);
}

static void invalid_edits(void)
{
    Bank b={0};
    Sound s=fixture(), got=initial_sound(), before=got;
    uint8_t wire[BANK_BYTES], check[BANK_BYTES];
    assert(bank_put(&b,0,"Keep",&s) && bank_encode(&b,wire));
    assert(!bank_put(NULL,0,"Test",&s) && !bank_put(&b,0,"Test",NULL));
    assert(!bank_get(NULL,0,&got) && !bank_get(&b,0,NULL) && !bank_name(NULL,0));
    assert(!bank_encode(NULL,wire) && !bank_encode(&b,NULL));
    assert(!bank_decode(NULL,wire,BANK_BYTES) && !bank_decode(&b,NULL,BANK_BYTES));
    assert(!bank_name(&b,16) && !bank_put(&b,16,"Overflow",&s) && !bank_get(&b,~0u,&got));
    const char *names[]={NULL,"","   ","\x7f","\xff","bad\n","1234567890123456"};
    for (size_t i=0;i<sizeof names/sizeof *names;++i) assert(!bank_put(&b,0,names[i],&s));
    s.cables.from[0]=PINK;
    assert(!bank_put(&b,0,"Bad",&s));
    s=fixture(); s.cables.from[ESP_IN]=JACK_COUNT;
    assert(!bank_put(&b,0,"Bad",&s));
    s=fixture(); s.range2=-1;
    assert(!bank_put(&b,0,"Bad",&s));
    s=fixture(); s.mix2=NAN;
    assert(!bank_put(&b,0,"Bad",&s));
    assert(bank_encode(&b,check) && !memcmp(check,wire,BANK_BYTES));
    b.slot[0][70]^=1;
    assert(!bank_get(&b,0,&got) && !bank_encode(&b,check));
    same_sound(&got,&before);
    assert(!memcmp(check,wire,BANK_BYTES));
}

/* Reseal malformed inputs so tests reach the semantic checks. */
static void seal(uint8_t *p, size_t length, uint32_t polynomial)
{
    uint32_t c=UINT32_MAX;
    for (size_t i=0;i<length-4;++i) {
        c^=p[i];
        for (int j=0;j<8;++j) c=(c>>1)^(polynomial & (0u-(c&1u)));
    }
    for (int j=0;j<4;++j) p[length-4+j]=(uint8_t)(~c>>(8*j));
}

static void corruption(void)
{
    Bank src={0}, live={0};
    Sound a=initial_sound(), b=fixture();
    uint8_t wire[BANK_BYTES], bad[BANK_BYTES], saved[BANK_BYTES], check[BANK_BYTES];
    assert(bank_put(&src,0,"First",&a) && bank_put(&src,15,"Last",&b));
    assert(bank_put(&live,4,"Keep",&a) && bank_encode(&live,saved));
    assert(bank_encode(&src,wire));
    for (size_t n=0;n<BANK_BYTES;++n) {
        assert(!bank_decode(&live,wire,n));
        for (int bit=0;bit<8;++bit) {
            wire[n]^=1u<<bit;
            assert(!bank_decode(&live,wire,BANK_BYTES));
            wire[n]^=1u<<bit;
        }
    }
    assert(!bank_decode(&live,wire,BANK_BYTES+1) && !bank_decode(&live,wire,SIZE_MAX));
    enum { LAST=8+15*184, REC=LAST+16 };
    memcpy(bad,wire,BANK_BYTES);
    memcpy(bad+REC,wire+24,168); /* substitute another intact record */
    assert(!bank_decode(&live,bad,BANK_BYTES));
    memcpy(bad,wire,BANK_BYTES);
    memset(bad+LAST,'x',16); /* no terminator */
    seal(bad,BANK_BYTES,0x82f63b78u);
    assert(!bank_decode(&live,bad,BANK_BYTES));

    static const struct { unsigned pos; uint8_t byte; } edits[]={
        {0,'X'},{4,2},{5,15},{6,0},{8+184+20,1}, /* hidden data in empty slot */
        {LAST,0},{LAST,31},{LAST,128},{LAST+5,'X'},
        {REC,'X'},{REC+4,2},{REC+5,1}, /* fractional switch */
        {REC+5+4*WIDTH+3,0x7f}, /* finite, out of range */
        {REC+5+4*PITCH_EG+3,0x7f}, /* NaN */
        {REC+5+4*WAVE1+3,0x7f}, /* infinity */
        {REC+149,1},{REC+163,JACK_COUNT},{REC+167,0}
    };
    for (size_t i=0;i<sizeof edits/sizeof *edits;++i) {
        memcpy(bad,wire,BANK_BYTES);
        bad[edits[i].pos]=edits[i].byte;
        if (edits[i].pos>=REC && edits[i].pos<REC+164) seal(bad+REC,168,0xedb88320u);
        seal(bad,BANK_BYTES,0x82f63b78u);
        assert(!bank_decode(&live,bad,BANK_BYTES));
    }
    assert(bank_encode(&live,check) && !memcmp(check,saved,BANK_BYTES));
}

/* One A/B transaction, fixed old/new order. Only an exact final marker
   publishes the new copy. No assumptions about real BSP header bytes. */
typedef struct { uint8_t prior[BANK_BYTES], next[BANK_BYTES], commit[4]; } Store;
static const uint8_t marker[4]={'D','O','N','E'};

static bool reboot(const Store *store, Bank *live)
{
    if (!memcmp(store->commit,marker,4) && bank_decode(live,store->next,BANK_BYTES))
        return true;
    return bank_decode(live,store->prior,BANK_BYTES);
}

static bool publish(Store *store, const uint8_t *intended, size_t marker_bytes)
{
    Bank scratch;
    if (memcmp(store->next,intended,BANK_BYTES) || !bank_decode(&scratch,store->next,BANK_BYTES))
        return false;
    memcpy(store->commit,marker,marker_bytes);
    return marker_bytes==sizeof marker;
}

static void transactions(void)
{
    Store store;
    Bank live={0}, candidate={0};
    Sound old=initial_sound(), edit=fixture();
    uint8_t intended[BANK_BYTES], readback[BANK_BYTES];
    assert(bank_put(&live,0,"Original",&old) && bank_encode(&live,store.prior));
    candidate=live;
    assert(bank_put(&candidate,0,"Replacement",&edit) && bank_put(&candidate,15,"Copy",&old));
    assert(bank_encode(&candidate,intended));
    memset(store.commit,0xff,4);
    memcpy(store.next,store.prior,BANK_BYTES); /* failed write: still valid but stale */
    assert(!publish(&store,intended,4));
    memcpy(store.next,intended,BANK_BYTES);
    store.next[100]^=1;
    assert(!publish(&store,intended,4));
    assert(memcmp(store.commit,marker,4));
    memset(store.next,0xff,BANK_BYTES);
    for (size_t cut=0;cut<=BANK_BYTES+4;++cut) {
        if (cut && cut<=BANK_BYTES) store.next[cut-1]=intended[cut-1];
        if (cut>=BANK_BYTES) assert(publish(&store,intended,cut-BANK_BYTES)==(cut==BANK_BYTES+4));
        live=(Bank){0};
        assert(reboot(&store,&live) && bank_encode(&live,readback));
        assert(!memcmp(readback,cut==BANK_BYTES+4?intended:store.prior,BANK_BYTES));
    }
    store.next[100]^=1;
    assert(reboot(&store,&live) && bank_encode(&live,readback));
    assert(!memcmp(readback,store.prior,BANK_BYTES));
    store.prior[200]^=1;
    live=candidate;
    assert(!reboot(&store,&live) && bank_encode(&live,readback));
    assert(!memcmp(readback,intended,BANK_BYTES));
}

int main(void)
{
    slots();
    invalid_edits();
    corruption();
    transactions();
    printf("bank OK: %u slots, %u bytes, %u bit flips, %u power-cut boundaries\n",
           (unsigned)BANK_SLOTS,(unsigned)BANK_BYTES,8u*BANK_BYTES,BANK_BYTES+5u);
    return 0;
}
