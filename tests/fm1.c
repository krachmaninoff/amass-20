/* Exercise the exact unity callback implementation with the pinned plat.h
   and memory-only I/O doubles. No hardware addresses are dereferenced. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../platform/fm1/app.h"
#include "../build/fm1-base/device/storage.c"
#define MQ 64u
#define AM_TEST_RINGS 1
#define FM1B_TRS 1
static uint32_t mi_w,mi_r,midi_in_overflow;
static struct { uint32_t drops; } um;
static void lcd_sync(void);
static void lcd_blit(uint32_t,uint32_t,uint32_t,uint32_t,const uint16_t *);
#include "../platform/fm1/app.c"

static uint32_t buttons,keys,ticks,packet,tx[256],writes,tx_count,room=MQ,link_id;
static struct { uint32_t packet,delay; int port; } rx[256];
static uint32_t delay;
static int turns[NE],source,host,loss,depth,blits,usb_route,fail;
static uint8_t flash[8192];
static int32_t output[512],playback[512];
static uint16_t displayed[240*240];
static uint32_t clock_origin,clock_step,boot_bytes,boot_max,boot_frame,boot_frames;
static bool window_busy;
static uint16_t window_copy[240*AM_BOOT_ROWS];
static bool alive=true,inject_edit,inject_save,inject_validation,inject_tick,read_error,stale;
static void block(void);

static void queue(int port,uint32_t p,uint32_t dt) {
    assert(mi_w-mi_r<256);
    rx[mi_w%256].packet=p; rx[mi_w%256].port=port; rx[mi_w%256].delay=dt;
    ++mi_w;
}

uint32_t plat_lock(void) { return depth++; }
void plat_unlock(uint32_t f) { assert(--depth==(int)f); }
void plat_log(const char *text) { (void)text; }
/* The board accumulates tick differences: a TIMER4 wrap does not reset ms. */
uint32_t plat_ms(void) { return (ticks-clock_origin)/AM_BOOT_TICKS; }
uint32_t plat_ticks24(void) { ticks+=clock_step; return ticks; }
uint32_t plat_keys(void) { return keys; }
uint32_t plat_buttons(void) { return buttons; }
int32_t plat_enc(int i) {
    if (inject_edit) { inject_edit=false; assert(!depth); block(); }
    int d=turns[i]; turns[i]=0; return d;
}
int plat_midi_in(uint32_t *p,int *port) {
    if (inject_tick) { /* TIMER5 nests after audio takes its private scan batch */
        inject_tick=false; assert(!depth);
        keys=0; app_tick(); keys=4; app_tick();
    }
    if (mi_r!=mi_w) {
        unsigned i=mi_r++%256;
        *p=rx[i].packet; *port=rx[i].port; delay=rx[i].delay;
        return 1;
    }
    delay=0;
    *p=packet; *port=source; packet=0; return *p!=0;
}
uint32_t plat_midi_in_t24(void) { return ticks-544u*256+delay; }
uint32_t plat_midi_out_room(uint32_t to) { assert(to==TO_USB); return room; }
uint32_t plat_midi_out_link(void) { return link_id; }
int plat_usb_alive(void) { return alive; }
static uint8_t sent_patch[3][AM_FRAME_LEN];
static unsigned sent_frames;
uint32_t plat_sysex_room(void) { return 192; }
int plat_sysex_send(const uint8_t *p,uint32_t n) {
    assert(!depth && n==AM_FRAME_LEN && sent_frames<3);
    memcpy(sent_patch[sent_frames++],p,n);
    return 0;
}
void plat_midi_send(uint32_t p,uint32_t to) {
    assert(to==TO_USB && tx_count<256 && room && !depth); --room; tx[tx_count++]=p;
}
void plat_usb_host(int on) { assert(!depth && room==MQ); host=on; loss=1; }
int plat_usb_host_state(void) { return host?USBH_CONNECTED:USBH_OFF; }
int plat_usb_lost(void) { int x=loss; loss=0; return x; }
void plat_usb_audio_route(int on) { usb_route=on; }
const int32_t *plat_usb_audio_in(void) { assert(usb_route && !host); return playback; }
const uint8_t *plat_data(uint32_t off) {
    assert(!depth && off>=AM_BANK_BASE && off<AM_BANK_BASE+sizeof flash);
    if (inject_validation) {
        inject_validation=false;
        queue(PORT_TRS,0x40509009u,0); block();
    }
    return flash+off-AM_BANK_BASE;
}
/* Pinned A/B implementation, including its commit-last order, over RAM. */
static int st_read(uint32_t off,void *dst,uint32_t len) {
    assert(!depth && off>=AM_BANK_BASE && off+len<=AM_BANK_BASE+sizeof flash);
    if (read_error) return -1;
    memcpy(dst,flash+(off-AM_BANK_BASE),len);
    if (stale && len==4096) ((uint8_t*)dst)[4095]^=1;
    return 0;
}
static int st_erase(uint32_t off) {
    assert(!depth && am_bus.saving && (off==AM_BANK_BASE || off==AM_BANK_BASE+4096));
    memset(flash+(off-AM_BANK_BASE),255,4096);
    return 0;
}
static int st_prog(uint32_t off,const void *src,uint32_t len) {
    assert(!depth && am_bus.saving && off>=AM_BANK_BASE && off+len<=AM_BANK_BASE+sizeof flash);
    uint8_t *p=flash+(off-AM_BANK_BASE);
    for (unsigned i=0;i<len;++i) assert(p[i]==255);
    memcpy(p,src,len);
    return 0;
}
int plat_store_size(uint32_t obj) {
    assert(obj==OBJ_BANK && !depth);
    return fail==3?BANK_BYTES+1:st_size(obj);
}
int plat_store_load(uint32_t obj,void *dst,uint32_t max) {
    assert(obj==OBJ_BANK && max==AM_STORE_BYTES && !depth);
    int len=st_load(obj,dst,max);
    if (fail==2 && am_bus.saving && len>100) ((uint8_t*)dst)[100]^=1;
    return len;
}
int plat_store_save(uint32_t obj,const void *src,uint32_t len) {
    assert(obj==OBJ_BANK && (len==BANK_BYTES || len==AM_STORE_BYTES) && !depth && am_bus.saving);
    ++writes;
    if (fail==1) return -9;
    if (inject_save) {
        keys=1; app_tick();
        queue(PORT_USB,0x40579009u,0); block();
        for (unsigned i=0;i<512;++i) assert(!output[i]);
        assert(am_audio.note==-1);
        queue(PORT_TRS,0x40579009u,0);
    }
    return st_save(obj,src,len);
}
static void lcd_sync(void) {
    assert(!depth);
    if (window_busy) assert(!memcmp(window_copy,am_window,sizeof window_copy));
    window_busy=false;
}
static void lcd_blit(uint32_t x,uint32_t y,uint32_t w,uint32_t h,const uint16_t *data) {
    assert(!depth && !window_busy && w && x+w<=240 && y+h<=240);
    if (data==am_window) {
        assert(h==AM_BOOT_ROWS && !(x&1) && !(w&1));
        memcpy(window_copy,data,sizeof window_copy);
        window_busy=true;
        if (boot_frame!=am_ui.intro_frame) {
            boot_frame=am_ui.intro_frame;
            ++boot_frames;
            boot_bytes=0;
        }
        boot_bytes+=w*h*2+11; /* two address windows and RAMWR */
        if (boot_bytes>boot_max) boot_max=boot_bytes;
    } else assert(!x && w==240 && h==AM_STRIP);
    for (unsigned j=0;j<h;++j) for (unsigned i=0;i<w;++i) {
        uint16_t p=data[j*w+i];
        displayed[(y+j)*240+x+i]=(uint16_t)(p<<8|p>>8);
    }
    ++blits;
}
static void block(void) {
    ticks+=544u*256;
    app_render(output,256,4096);
    for (int i=0;i<512;i+=2) assert(output[i]==output[i+1] && output[i]<=8388607 && output[i]>=-8388608);
}
static void tap(int button) {
    buttons=1u<<button; app_input_only(); buttons=0; app_input_only();
}
static void rotate(int encoder,int delta) {
    turns[encoder]=delta; app_input_only();
}
static void boot(void) {
    keys=buttons=0; room=MQ; host=loss=0; alive=true;
    app_init(); app_ui_init();
    assert(!am_lib.index && !am_lib.open && !am_ui.octave && !am_held);
    for (int i=0;i<9;++i) app_frame();
    assert(blits && !memcmp(displayed,am_frame,sizeof displayed));
}

static void startup_motion(void)
{
    static uint16_t expected[240*240];
    /* TIMER4 wraps during the pre-UI part. Advance it by 1 ms per clock read
       only while exercising the real device settling loop. */
    clock_origin=ticks=UINT32_MAX-200*AM_BOOT_TICKS;
    app_splash(); app_init();
    ticks+=31*AM_BOOT_TICKS; /* first advancing read lands at 32 ms */
    clock_step=AM_BOOT_TICKS;
    am_boot_wait(400);
    clock_step=0;
    assert(plat_ms()==432 && boot_frames==25 && !window_busy && am_ui.boot_pending);
    assert(!memcmp(displayed,am_frame,sizeof displayed));
    unsigned last=am_ui.intro_frame;
    app_ui_init();
    assert(am_ui.intro && am_ui.intro_frame>=last && am_ui.intro_frame<=last+1);
    for (unsigned ms=448;ms<STARTUP_MS;ms+=STARTUP_FRAME_MS) {
        ticks=clock_origin+(am_ui.started+ms)*AM_BOOT_TICKS;
        app_frame();
        startup_draw(expected,ms);
        assert(am_ui.intro && !memcmp(displayed,expected,sizeof displayed));
        int before=blits;
        app_frame();
        assert(blits==before);
    }
    assert(boot_max<12000); /* <8 ms of wire time at 12 MHz */
    printf("Boot: %u moving frames, peak %u bytes/frame including window commands\n",boot_frames,boot_max);
    ticks=clock_origin+(am_ui.started+STARTUP_MS)*AM_BOOT_TICKS;
    app_frame();
    startup_draw(expected,STARTUP_MS);
    assert(am_ui.intro && !memcmp(displayed,expected,sizeof displayed));
    int held_blits=blits;
    ticks+=999*AM_BOOT_TICKS;
    app_frame();
    assert(am_ui.intro && blits==held_blits);
    ticks+=AM_BOOT_TICKS;
    for (int i=0;i<9;++i) app_frame();
    assert(!am_ui.intro && !memcmp(displayed,am_frame,sizeof displayed));
    assert(!am_lib.dirty && !writes && !tx_count);
    for (int j=1;j<KEY_CV;++j) assert(!am_edit.cables.from[j]);
    /* No replay on returning from platform menus. */
    app_ui_init(); assert(!am_ui.intro);
    /* A button during the device wait must cancel, not consume the action. */
    app_splash(); app_init(); buttons=1u<<B_HOME; app_tick();
    clock_step=AM_BOOT_TICKS; am_boot_wait(400); clock_step=0;
    app_ui_init(); assert(!am_ui.intro && am_ui.page==AM_FILTER);
    buttons=0;
    boot(); rotate(EN_K1,1); assert(!am_ui.intro);
    boot(); am_bus.gate=true; app_frame(); assert(!am_ui.intro);
    clock_origin=ticks=0;
}
static void select_jack(int j) {
    /* Step vertically in a complete column; column six skips two blanks. */
    if (am_cursor.focus==TOTAL || am_cursor.focus==SWITCH ||
        am_cursor.focus==MOD_OUT || am_cursor.focus==DETECT) rotate(EN_SELECT,1);
    for (int r=0;r<6;++r) {
        int start=am_cursor.focus;
        for (int c=0;c<6;++c) {
            if (am_cursor.focus==j) { tap(B_SEL); return; }
            rotate(EN_SELECT,1);
            if (am_cursor.focus==start) break;
        }
        rotate(EN_K1,1);
    }
    assert(0 && "unreachable jack");
}

static void scans(void)
{
    boot(); tx_count=0;
    /* No UI pass during this entire gesture, including octave changes. */
    keys=1; app_tick(); buttons=1u<<B_OCTUP; app_tick(); buttons=0; app_tick();
    block(); assert(am_audio.note==53 && tx[0]==0x40359009u);
    keys=3; app_tick(); block(); assert(am_audio.note==66);
    keys=1; app_tick(); block(); assert(am_audio.note==53 && tx[2]==0x00428008u);
    keys=0; app_tick(); block(); assert(am_audio.note==-1 && tx[3]==0x00358008u);
    app_panic(); block();
    keys=1; app_input_only(); keys=0; app_input_only(); block();
    assert(!am_audio.muted && am_audio.note==-1 && am_audio.voice.b.value>0);
    assert(tx_count==6 && tx[4]==0x40419009u && tx[5]==0x00418008u);
    bool sounded=false;
    for (unsigned i=0;i<512;++i) sounded|=output[i]!=0;
    assert(sounded);
    keys=2; app_tick(); app_panic(); app_tick(); block();
    assert(am_audio.muted && tx_count==6); /* held at panic cannot re-arm */
    keys=0; app_tick(); keys=2; app_tick(); block(); assert(am_audio.note==66);
    for (unsigned i=0;i<AM_SCANS+1;++i) { keys^=2; app_tick(); }
    block(); assert(am_audio.muted && !am_stream.outstanding && am_bus.scan_overflows==1);
    keys=1; app_tick(); block(); assert(am_audio.note==65);
    keys=0; app_tick(); block(); assert(am_audio.note==-1);
    uint32_t sent=tx_count;
    ticks=0xffff0000u;
    keys=1; app_tick(); tap(B_OCTDN); keys|=1u<<12; app_tick(); block();
    assert(am_audio.note==65 && tx_count==sent+1);
    keys=1u<<12; app_tick(); inject_tick=true; block();
    assert(am_audio.note==65 && tx_count==sent+1);
    block(); assert(am_audio.note==55 && tx_count==sent+3 && tx[sent+1]==0x00418008u);
    app_panic(); block(); assert(!am_stream.outstanding);
}

static void sessions(void)
{
    boot(); tx_count=0;
    queue(PORT_TRS,0x40399009u,0); queue(PORT_USB,0x40429009u,0); block();
    assert(am_audio.note==66);
    for (unsigned i=0;i<130;++i) queue(PORT_USB,0x40509009u,0);
    queue(PORT_TRS,0x403a9009u,0);
    loss=1; block(); assert(am_audio.note==57 && mi_w-mi_r==67);
    block(); block(); assert(am_audio.note==58 && mi_w==mi_r);
    queue(PORT_USB,0x40609009u,544*256); block(); assert(am_audio.count==1);
    ++link_id; block(); assert(!am_audio.count && am_audio.note==58);
    queue(PORT_USB,0x40609009u,0); block(); assert(am_audio.note==96);
    alive=false; block(); assert(am_audio.note==58);
    alive=true; queue(PORT_USB,0x40609009u,0); block(); assert(am_audio.note==96);
    midi_in_overflow=1; block(); assert(!midi_in_overflow && am_audio.note==58);
    ++um.drops; block(); assert(am_audio.note==-1 && am_stream.faults==2);
    for (unsigned i=0;i<140;++i) queue(i%2?PORT_USB:PORT_TRS,0x404a9009u,0);
    tap(B_PLAY); block(); block(); block(); assert(am_audio.muted && am_audio.note==-1);
    /* Future-stamped packets already own scheduler slots. Leave the rest in HAL. */
    for (unsigned i=0;i<ENGINE_PACKETS;++i) queue(PORT_USB,0x40409009u,544*256);
    block(); assert(am_audio.count==ENGINE_PACKETS);
    queue(PORT_USB,0x00408008u,0); block(); assert(am_audio.note==64 && mi_w!=mi_r);
    block(); assert(am_audio.note==-1 && !am_audio.overflows);
    tap(B_GLO); room=2; keys=3; app_tick(); block();
    assert(tx_count==1 && am_audio.note==54); /* reserve room for owed off */
    tap(B_SEL); assert(!host);
    room=0; keys=0; app_tick(); block(); tap(B_SEL); assert(!host && tx_count==1);
    room=1; block(); assert(tx_count==2 && tx[1]==0x00358008u);
    tap(B_SEL); assert(!host);
    room=MQ; block(); block();
    queue(PORT_USB,0x40509009u,0); tap(B_SEL); loss=0; block();
    assert(host && am_audio.note==-1); /* old role even without explicit loss */
    keys=1; app_tick(); block(); assert(tx_count==3);
    ++link_id; keys=0; app_tick(); block(); assert(tx_count==3); /* no off to replacement */
}

static void edits_and_save(void)
{
    memset(flash,255,sizeof flash); boot();
    tap(B_HOME);
    float old_peak=am_edit.filters.lp_peak;
    queue(PORT_USB,0x7f4ab00bu,0); inject_edit=true; rotate(EN_K4,3); block();
    assert(am_audio.target.filters.lp_hz==15000 && am_edit.filters.lp_hz==15000);
    assert(am_edit.filters.lp_peak!=old_peak && am_audio.target.filters.lp_peak==am_edit.filters.lp_peak);
    queue(PORT_USB,0x0047b00bu,0); inject_edit=true; rotate(EN_K4,3); block();
    assert(am_audio.target.filters.lp_peak==0 && am_edit.filters.lp_peak==0);
    uint32_t before=writes;
    tap(B_SAVE);
    keys=1; app_tick(); keys=0; app_tick(); tap(B_SEL); assert(writes==before);
    app_panic(); block();
    queue(PORT_USB,0x40419009u,544*256); tap(B_SEL); assert(writes==before);
    block(); tap(B_SEL); assert(am_audio.count && writes==before);
    app_panic(); block();
    queue(PORT_USB,0x7f47b00bu,0); inject_edit=true; tap(B_SEL);
    assert(writes==before && am_edit.filters.lp_peak==1 && am_lib.dirty);
    inject_validation=true; tap(B_SEL);
    assert(am_audio.note==80 && writes==before && am_lib.open && am_lib.dirty);
    app_panic(); block();
    inject_save=true; tap(B_SEL); inject_save=false;
    assert(writes==before+1 && !am_bus.saving && !am_lib.open && !am_lib.dirty);
    block(); assert(am_audio.note==-1 && !am_stream.outstanding);
    keys=0; app_tick(); keys=1; app_tick(); block(); assert(am_audio.note==53);
    boot(); assert(!am_ui.blocked && bank_name(&am_lib.bank,0));
}

static void ownership(void)
{
    /* A valid winning bank alone cannot authorize erasing its neighbour. */
    uint32_t before=writes;
    static uint8_t prior[8192];
    memcpy(prior,flash,sizeof prior);
    const unsigned offsets[]={0,4,6,8,12,16,20,27,28,32,255,256,256+BANK_BYTES,4095};
    for (unsigned i=0;i<sizeof offsets/sizeof offsets[0];++i) {
        memcpy(flash,prior,sizeof flash);
        unsigned off=offsets[i];
        flash[off]^=1;
        if (off<28) { /* include structurally foreign but CRC-valid records */
            uint32_t crc=st_crc32(flash,28); memcpy(flash+28,&crc,sizeof crc);
        }
        boot(); assert(am_ui.blocked);
        tap(B_SAVE); tap(B_SEL); tap(B_SEL); assert(writes==before);
    }
    memcpy(flash,prior,sizeof flash);
    memset(flash,255,256); boot(); assert(am_ui.blocked); /* valid payload, torn commit */
    memcpy(flash,prior,sizeof flash);
    read_error=true; boot(); assert(am_ui.blocked); read_error=false;
    fail=3; boot(); assert(am_ui.blocked); fail=0;
    boot(); assert(!am_ui.blocked);
    flash[125]=0; tap(B_SAVE); tap(B_SEL);
    assert(am_ui.blocked && writes==before && flash[125]==0);
    memset(flash,255,sizeof flash); flash[8191]=0;
    boot(); assert(am_ui.blocked);
    stale=true; boot(); assert(am_ui.blocked); stale=false;
}

static void performance(void)
{
    boot();
    tap(B_GLO); tap(B_FX); assert(am_ui.page==AM_ANALOG);
    tap(B_SEL); rotate(EN_K2,20); rotate(EN_K4,1); block(); block();
    assert(am_audio.voice.analog.drive==100 && am_ui.travel && !am_lib.dirty);
    tap(B_PLAY); block(); assert(am_audio.voice.analog.character==65);
    tap(B_SEL); block(); assert(!am_audio.voice.analog.drive);
    tap(B_HOME); rotate(EN_K1,-200); rotate(EN_K1,50); block();
    assert(am_audio.target.filters.hp_hz==500);
    boot();
    assert(!am_ui.travel && !am_ui.colored);
    tap(B_GLO); tap(B_GLO);
    assert(am_ui.page==AM_MIDI);
    rotate(EN_K1,2); tap(B_FX); block();
    queue(PORT_USB,0x0007c00c,0); block(); app_input_only();
    assert(!am_lib.index);
    queue(PORT_USB,0x0007c10c,0); block(); app_input_only(); block();
    assert(am_lib.index==7 && am_ui.page==AM_MIDI && !am_lib.dirty);
    queue(PORT_USB,0x0100b10b,0); queue(PORT_USB,0x000fc10c,0); block(); app_input_only();
    assert(am_lib.index==7 && !am_lib.open); /* empty user slot */
    rotate(EN_SELECT,WIDTH); tap(B_EDIT);
    queue(PORT_TRS,0x7f40b10b,0); block(); assert(am_bus.midi.learning);
    queue(PORT_TRS,0x7f11b10b,0); block(); assert(!am_bus.midi.learning && !am_lib.dirty);
    queue(PORT_TRS,0x7f11b10b,0); block(); app_input_only(); block();
    assert(am_lib.dirty && am_audio.target.width==1);
    queue(PORT_TRS,0x0002c10c,0); block(); app_input_only(); assert(am_lib.index==7);
    tap(B_LFO); assert(!am_bus.mapping[WIDTH]);
    queue(PORT_USB,0x40459109,0); block(); assert(am_audio.note==69);
    rotate(EN_K1,1); block(); assert(am_audio.note==-1);
    rotate(EN_K4,3); tap(B_ENV);
    unsigned sent=tx_count;
    tap(B_SEL); block();
    assert(am_bus.midi.running && am_audio.mg_ticks==24 && am_audio.sync_hz==2);
    assert(tx_count==sent+2 && tx[sent]==0xfa0f && tx[sent+1]==0xf80f);
    room=0; tap(B_SEL); block(); assert(am_stream.clock_tx);
    room=MQ; block(); assert(!am_stream.clock_tx && tx[tx_count-1]==0xfc0f);
    uint32_t hold=am_audio.voice.mg;
    block(); assert(am_audio.voice.mg==hold);
    rotate(EN_K2,1); block(); sent=tx_count;
    queue(PORT_USB,0xfa0f,0); block(); assert(!am_bus.midi.running);
    queue(PORT_TRS,0x0002f203,0); queue(PORT_TRS,0xfb0f,0); queue(PORT_TRS,0xf80f,0);
    block(); assert(am_audio.midi.clock.position==13 && am_audio.voice.mg==0x80000000u);
    for (int i=0;i<50;++i) block();
    assert(am_bus.midi.lost && !am_bus.midi.running && tx_count==sent);
    rotate(EN_K2,1); block(); queue(PORT_USB,0xfa0f,0); queue(PORT_USB,0xf80f,0);
    block(); assert(am_bus.midi.running && am_audio.midi.clock.position==1);
    loss=1; block(); assert(!am_bus.midi.running && am_bus.midi.lost);
    tap(B_HOME); assert(am_ui.page==AM_FILTER);
    puts("MIDI routing, protected program recall, learn, clock TX, SPP, sync and loss passed");
}

static void living_patchbay(void)
{
    memset(flash,255,sizeof flash); boot();
    tap(B_ARP); assert(am_lib.order==ORDER_MIX); rotate(EN_K2,2);
    assert(am_lib.count==1 && am_lib.index==CLASSIC_COUNT && am_lib.rack==RACK_CLASSIC);
    tap(B_ARP); rotate(EN_K1,1); rotate(EN_PRESET,-12); tap(B_SEL); block();
    assert(am_edit.cables.from[TOTAL]==WHEEL && am_edit.hp_mg && am_edit.lp_mg);
    tap(B_ARP); rotate(EN_PRESET,-29); tap(B_SEQ); am_draw(); tap(B_SEL); block();
    assert(am_cursor.focus==FREQ && am_edit.cables.from[FREQ]==HOLD);
    tap(B_EDIT); block(); assert(am_cursor.confirm==CONFIRM_PULL && am_audio.target.cables.from[FREQ]==HOLD && !am_lib.dirty);
    tap(B_HOME); assert(!am_cursor.confirm && am_edit.cables.from[FREQ]==HOLD);
    tap(B_EDIT); tap(B_SEL); rotate(EN_K2,1); int other=am_cursor.focus;
    assert(other!=FREQ && am_edit.cables.from[other]);
    tap(B_EDIT); tap(B_SEL); tap(B_FX); tap(B_FX);
    assert(am_edit.cables.from[other] && am_edit.cables.from[FREQ]==HOLD);
    rotate(EN_K3,1); assert(am_cursor.view==PATCH_PROBE); am_draw();
    rotate(EN_K3,1); assert(am_cursor.view==PATCH_ROUTES); am_draw();
    tap(B_FX); assert(!am_edit.cables.from[FREQ]);
    tap(B_EDIT); tap(B_SEL); assert(!am_cursor.future && am_cursor.view==PATCH_GRID);
    tap(B_ARP); rotate(EN_PRESET,1); tap(B_SEL);
    assert(am_lib.status==LIB_DISCARD && am_lib.open);
    tap(B_HOME); tap(B_HOME); assert(am_lib.dirty && !am_edit.cables.from[FREQ]);
    tap(B_GLO); tap(B_EDIT); tap(B_LFO); rotate(EN_SELECT,1);
    assert(am_ui.page==AM_ESP && am_bus.esp && am_bus.stable);
    for (int i=0;i<512;++i) playback[i]=8000000;
    for (int i=0;i<6;++i) block();
    assert(am_bus.signals.linked && am_bus.signals.peak && am_bus.signals.gate);
    am_draw(); tap(B_GLO); rotate(EN_SELECT,RACK_BELL); tap(B_SEL); block();
    tap(B_GLO); tap(B_ENV); assert(am_ui.page==AM_PREFS);
    tap(B_EDIT); app_input_only(); app_input_only(); assert(sent_frames==3);
    tap(B_HOME); tap(B_GLO); rotate(EN_SELECT,-RACK_BELL); tap(B_SEL); block();
    assert(!am_lib.rack); tap(B_GLO); tap(B_ENV);
    unsigned before=writes;
    tap(B_SEL);
    assert(!app_sysex((const uint8_t *)"unrelated",9));
    assert(app_sysex(sent_patch[1]+1,AM_FRAME_LEN-2) && !am_ui.receiving);
    tap(B_SEL); ticks+=16000u*24000; app_input_only(); assert(!am_ui.receiving);
    for (int pass=0;pass<2;++pass) {
        tap(B_SEL); sent_patch[0][15]^=1;
        for (int i=0;i<3;++i) assert(app_sysex(sent_patch[i]+1,AM_FRAME_LEN-2));
        assert(am_ui.staged==(pass==1));
    }
    tap(B_SEL); assert(am_ui.page==AM_PATCH && am_lib.dirty && writes==before);
    block(); assert(am_lib.rack==RACK_BELL && am_audio.voice.rack.id==RACK_BELL);
    tap(B_PLAY); block(); block();
    tap(B_SAVE); tap(B_SEL); assert(!am_lib.open && st_size(OBJ_BANK)==BANK_BYTES);
    tap(B_GLO); tap(B_GLO); rotate(EN_K1,4); rotate(EN_K3,23); tap(B_EDIT); block();
    queue(PORT_TRS,0x4010b30b,0); block(); assert(am_bus.mapping[0]==16);
    tap(B_GLO); tap(B_FX); tap(B_SEL); rotate(EN_K2,3); tap(B_FX); tap(B_ENV);
    rotate(EN_K1,1); rotate(EN_K2,-1); rotate(EN_K3,1); rotate(EN_K4,1); tap(B_FX);
    block(); am_draw(); before=writes; tap(B_SAVE); assert(writes==before); tap(B_SAVE);
    assert(writes==before+1 && st_size(OBJ_BANK)==AM_STORE_BYTES);
    app_init(); block();
    assert(am_extended && !am_ui.blocked && am_ui.recall && am_lib.index==FACTORY_COUNT);
    assert(am_saved[14]==49 && am_lib.rack==RACK_BELL && am_audio.voice.rack.id==RACK_BELL);
    assert(am_bus.midi.channel==4 && am_bus.midi.bpm==143 && am_bus.mapping[0]==16);
    assert(am_ui.colored && am_ui.analog.drive==55 && am_bus.stable && !am_bus.feedback);
    assert(am_audio.low_first && am_audio.midi.ignore_sustain && am_audio.free_on_loss);
    queue(PORT_USB,0x403c9309u,0); queue(PORT_USB,0x7f40b30bu,0); block();
    assert(am_audio.note==60);
    queue(PORT_USB,0x003c8308u,0); block(); assert(am_audio.note==-1);
    engine_key(&am_audio,0,66); engine_key(&am_audio,1,55); assert(am_audio.note==55);
    engine_key(&am_audio,1,-1); assert(am_audio.note==66);
    tap(B_PLAY); block(); tap(B_GLO); tap(B_ENV); tap(B_FX); tap(B_HOME); tap(B_EDIT);
    unsigned count=tx_count; rotate(EN_K1,1); block();
    assert(tx_count==count+1 && (tx[count]&0xffffff)==0x10b30b);
    queue(PORT_USB,0x0010b30b,0); block(); app_input_only(); block(); assert(tx_count==count+1);
    tap(B_PLAY); block(); tap(B_SAVE); tap(B_SEL); tap(B_SEL);
    assert(!am_lib.open && st_size(OBJ_BANK)==AM_STORE_BYTES);
    /* A structurally valid storage envelope cannot hide a malformed trailer. */
    uint8_t *sector=flash;
    assert(am_word(sector+12)==AM_STORE_BYTES);
    sector[256+BANK_BYTES+5]=17;
    uint32_t crc=st_crc32(sector+256+BANK_BYTES,56); memcpy(sector+256+BANK_BYTES+56,&crc,4);
    crc=st_crc32(sector+256,AM_STORE_BYTES); memcpy(sector+16,&crc,4);
    crc=st_crc32(sector,28); memcpy(sector+28,&crc,4);
    app_init(); assert(am_ui.blocked && !am_ui.recall);
    puts("Patch views, sorted recall, ESP, SysEx, feedback and settings migration passed");
}

static void rack_switches(void)
{
    memset(flash,255,sizeof flash); boot();
    assert(!am_lib.rack && !am_audio.rack);
    rotate(EN_PRESET,7); tap(B_SEL); block();
    tap(B_EDIT); tap(B_SEL); block();
    Sound edited=am_edit;
    unsigned history=am_cursor.past, before=writes;
    assert(history && am_lib.dirty);
    keys=1; app_tick(); block();
    tap(B_ARP); rotate(EN_ALGO,-1); assert(!am_lib.count);
    tap(B_SEL); assert(am_lib.open && am_lib.status==LIB_READY);
    tap(B_ARP); rotate(EN_K1,2);
    assert(am_lib.count==FACTORY_COUNT && am_lib.index==7 && am_lib.order==ORDER_SYNTH);
    rotate(EN_PRESET,41); assert(am_lib.index==CLASSIC_COUNT);
    tap(B_EDIT); assert(am_lib.choice==RACK_FOLD && am_lib.synths);
    rotate(EN_SELECT,1); block(); assert(!am_audio.rack);
    tap(B_SEL); block();
    assert(am_lib.index==7 && am_audio.voice.rack.id==RACK_PHASE && am_audio.note==53);
    assert(am_lib.dirty && am_cursor.past==history && !memcmp(&am_edit,&edited,sizeof edited));
    tap(B_ARP); assert(am_lib.index==CLASSIC_COUNT); rotate(EN_PRESET,-41);
    tap(B_EDIT); tap(B_SEL); block();
    assert(!am_audio.rack && am_lib.dirty && am_cursor.past==history);
    for (unsigned id=1;id<RACK_COUNT;++id) {
        tap(B_GLO); rotate(EN_SELECT,1); block();
        assert(am_ui.page==AM_RACK && am_ui.choice==id && am_audio.voice.rack.id==id-1);
        am_draw(); tap(B_HOME); assert(am_ui.page==AM_SETUP);
        rotate(EN_SELECT,1); tap(B_SEL); block(); am_draw();
        assert(am_cursor.rack==id && am_audio.voice.rack.id==id && am_audio.note==53);
        assert(am_lib.dirty && am_lib.index==7 && am_cursor.past==history);
        assert(!memcmp(&am_edit,&edited,sizeof edited));
    }
    int pulled=am_cursor.focus;
    assert(!am_edit.cables.from[pulled]);
    tap(B_FX); assert(am_edit.cables.from[pulled]==HOLD);
    tap(B_ARP); rotate(EN_PRESET,1); tap(B_SEL); tap(B_SEL); block();
    assert(am_lib.index==8 && !am_audio.rack && !am_lib.rack);
    tap(B_PLAY); block(); assert(!am_audio.voice.rack.id);
    assert(am_lib.index==8 && !am_audio.rack && !am_audio.voice.rack.id && writes==before);
    keys=0; app_tick(); block(); boot(); assert(!am_audio.rack && !am_lib.rack);
    rotate(EN_PRESET,7); tap(B_SEL); block();
    tap(B_GLO); rotate(EN_SELECT,RACK_FOLD); tap(B_SEL); block();
    tap(B_PLAY); block(); block();
    tap(B_SAVE); tap(B_SEL);
    assert(!am_lib.open && bank_rack(&am_lib.bank,0)==RACK_FOLD);
    boot(); rotate(EN_PRESET,FACTORY_COUNT); tap(B_SEL); block();
    assert(am_audio.voice.rack.id==RACK_FOLD && am_edit.cables.from[FREQ]==HOLD);
    tap(B_GLO); rotate(EN_SELECT,1); tap(B_SEL); block();
    tap(B_PLAY); block(); block(); tap(B_SAVE); tap(B_SEL);
    assert(am_lib.status==LIB_OVERWRITE && bank_rack(&am_lib.bank,0)==RACK_FOLD);
    tap(B_SEL); assert(!am_lib.open && bank_rack(&am_lib.bank,0)==RACK_PHASE);
    tap(B_GLO); tap(B_ENV); rotate(EN_K4,1); tap(B_SAVE); tap(B_SAVE);
    app_init(); block(); assert(am_lib.index==FACTORY_COUNT && am_audio.voice.rack.id==RACK_PHASE);
    am_bus.midi.programs=true;
    queue(PORT_USB,0x0007c00c,0); block(); app_input_only(); block();
    assert(am_lib.index==7 && am_audio.voice.rack.id==RACK_CLASSIC);
    queue(PORT_USB,0x0040c00c,0); block(); app_input_only(); block();
    assert(am_lib.index==48 && am_audio.voice.rack.id==RACK_FOLD);
    queue(PORT_USB,0x0030c00c,0); block(); app_input_only(); block();
    assert(am_lib.index==FACTORY_COUNT && am_audio.voice.rack.id==RACK_PHASE);
}

int main(void)
{
    (void)st_pooled; (void)st_load_head; (void)st_load_at; (void)st_load_prev;
    memset(flash,255,sizeof flash);
    startup_motion();
    boot();
    assert(!am_ui.blocked && usb_route && am_ui.intro);
    keys=1; app_input_only(); block();
    assert(!am_ui.intro && am_audio.note==53 && tx_count==1 && tx[0]==0x40359009u);
    tap(B_OCTUP); tap(B_HOME); tap(B_SEQ);
    assert(!am_cursor.confirm && am_audio.note==53);
    /* Every input reachable purely by detents. Fan out one output to all. */
    for (int j=1;j<KEY_CV;++j) { select_jack(WHEEL); select_jack(j); }
    block();
    for (int j=1;j<KEY_CV;++j) assert(am_audio.target.cables.from[j]==WHEEL);
    tap(B_SAVE); tap(B_SEL);
    assert(!writes && am_lib.open && am_lib.status==LIB_SAVE_FAILED);
    keys=0; app_input_only(); tap(B_PLAY); block();
    assert(tx_count==2 && tx[1]==0x00358008u);
    fail=1; tap(B_SEL); assert(writes==1 && am_lib.open && am_lib.dirty);
    fail=2; tap(B_SEL); assert(writes==2 && am_lib.open && !bank_name(&am_lib.bank,0));
    fail=0; tap(B_SEL); assert(writes==3 && !am_lib.open && !am_lib.dirty);
    boot();
    rotate(EN_PRESET,FACTORY_COUNT); tap(B_SEL); block();
    for (int j=1;j<KEY_CV;++j) assert(am_audio.target.cables.from[j]==WHEEL);
    bool visited[FACTORY_COUNT]={false};
    for (int i=0;i<FACTORY_COUNT;++i) {
        rotate(EN_PRESET,1); tap(B_SEL); block();
        assert(am_lib.index<FACTORY_COUNT && !visited[am_lib.index] && !am_lib.open);
        visited[am_lib.index]=true;
    }
    tap(B_ARP); rotate(EN_ALGO,1); assert(am_lib.group==GROUP_BASS);
    unsigned highlighted=am_lib.index;
    rotate(EN_K1,2); assert(am_lib.index==highlighted && am_lib.group==GROUP_BASS);
    tap(B_ARP); assert(am_lib.index==highlighted && !am_lib.group && am_lib.order==ORDER_SYNTH);
    tap(B_EDIT); assert(am_lib.synths); tap(B_HOME); assert(!am_lib.synths && am_lib.open);
    tap(B_HOME);
    tap(B_GLO); tap(B_SEL); block();
    assert(host && am_audio.midi.usb_role==MIDI_USB_HOST);
    source=PORT_TRS; packet=0x40409009u; block();
    source=PORT_USB; packet=0x40459009u; block();
    assert(am_audio.note==69 && tx_count==2);
    loss=1; block(); assert(am_audio.note==64);
    tap(B_PLAY); block(); assert(am_audio.muted && am_audio.note==-1);
    tap(B_SEL); block(); tap(B_EDIT);
    assert(!host && am_bus.esp);
    for (int i=0;i<512;++i) playback[i]=3000000;
    block(); assert(am_audio.midi.usb_role==MIDI_USB_DEVICE);
    ownership();
    flash[4096+99]=0; boot(); assert(am_ui.blocked);
    tap(B_SAVE); tap(B_SEL); tap(B_SEL); assert(writes==3 && am_lib.status==LIB_SAVE_FAILED);
    memset(flash,255,sizeof flash);
    scans(); sessions(); edits_and_save();
    performance();
    living_patchbay();
    rack_switches();
    assert(!depth);
    puts("FM-1 callback simulation passed: 15 cables, verified A/B reboot, rack recall, MIDI, CC, save races and refusal paths");
}
