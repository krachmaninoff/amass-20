/* Included in the verified fm1-base unity translation unit, after its HAL. */
#include "app.h"
#include "engine.h"
#include "controls.h"
#include "library.h"

enum { AM_PATCH, AM_FILTER, AM_MODULE, AM_SETUP, AM_MIDI, AM_ANALOG };
enum { AM_STRIP=8, AM_ROWS=240/AM_STRIP };
static PLAT_POOL Engine am_audio;
static PLAT_POOL Library am_lib;
static PLAT_POOL uint16_t am_frame[240*240], am_sent[240*240];
/* A narrow LCD window needs tightly packed, byte-swapped rows. */
enum { AM_BOOT_ROWS=4, AM_BOOT_TICKS=1000u*PLAT_TICKS_PER_US };
static PLAT_POOL uint16_t am_window[240*AM_BOOT_ROWS];
static uint32_t am_splash_at;
static PLAT_POOL uint8_t am_verify[BANK_BYTES];
static PLAT_POOL Bank am_check;
static Sound am_edit;
static Cursor am_cursor;
static struct {
    uint32_t buttons, keys, last_draw, strips;
    int octave, page, module, focus, wheel;
    bool redraw, host, esp, blocked, trace_gate, intro, boot_pending;
    Analog analog;
    bool colored,travel;
    uint32_t started, intro_frame;
} am_ui;

enum { AM_SCANS=16, AM_BATCH=8, AM_ROOM=64, AM_HZ=1, AM_PEAK=2 };
#define AM_REC (1u<<NKEYS)
typedef struct { uint32_t keys, at, link; int octave; } AmScan;

/* Timer may interrupt render. Main and timer share one scanner; render takes
   a bounded private batch. No LCD, engine or store operations under lock. */
static struct {
    Sound edit;
    bool pending, panic, host, usb_changed, esp, gate, active, saving, reset_wheel, manual_pending;
    unsigned cc_pending;
    float wheel, cc_hz, cc_peak;
    uint32_t keys, buttons, suppress, peak_ticks, overruns, scan_overflows;
    int octave;
    AmScan scans[AM_SCANS];
    unsigned read, write;
    int16_t scope[216];
    PanelMidi midi;
    Analog analog;
    uint8_t transport,program,bank[2][16],mapping[PARAMS],values[PARAMS];
    bool mapped;
} am_bus;
static AmScan am_batch[AM_BATCH];
static uint32_t am_held;
static struct {
    uint32_t link, drops, faults;
    bool online, flush_usb, flush_trs;
    int8_t tx[NKEYS]; /* negative = off owed; audio is the sole sender */
    unsigned outstanding, settling;
    bool clock_tx;
} am_stream;

/* Accepted, channel-filtered performance packets only. Learn excludes bank,
   mode, pedals, RPN/NRPN, wheel, panel switch and fixed filter controllers. */
static void am_perform(MidiEvent ev)
{
    unsigned kind=ev.status>>4,cc=ev.d1;
    uint8_t *bank=&am_bus.bank[ev.port!=MIDI_TRS][ev.status&15];
    if (kind==12 && am_bus.midi.programs) {
        unsigned id=*bank==1 && cc<BANK_SLOTS?FACTORY_COUNT+cc:
                    *bank==0 && cc<LIBRARY_COUNT?cc:LIBRARY_COUNT;
        am_bus.program=id<LIBRARY_COUNT?id+1:0;
    }
    if (kind!=11) return;
    if (!cc) { *bank=ev.d2; return; }
    if (cc==121) { *bank=0; return; }
    if (!((cc>=16 && cc<=31) || (cc>=75 && cc<=79) || (cc>=81 && cc<=83) ||
          (cc>=85 && cc<=90))) return;
    PanelMidi *m=&am_bus.midi;
    if (m->learning) {
        for (int i=0;i<PARAMS;++i) if (am_bus.mapping[i]==cc) am_bus.mapping[i]=0;
        am_bus.mapping[m->target]=cc;
        m->learning=false;
        return;
    }
    for (int i=0;i<PARAMS;++i) if (am_bus.mapping[i]==cc) {
        am_bus.values[i]=ev.d2+1;
        am_bus.mapped=true;
        break;
    }
}

static void am_publish(void);
static void am_remote(void)
{
    uint8_t values[PARAMS];
    uint32_t token=plat_lock();
    unsigned program=am_bus.program;
    bool mapped=am_bus.mapped;
    if (mapped) {
        memcpy(values,am_bus.values,sizeof values);
        memset(am_bus.values,0,sizeof values);
        am_bus.mapped=false;
    }
    am_bus.program=0;
    bool can_load=program && !am_bus.cc_pending && !mapped && !am_lib.open &&
                  !am_lib.dirty && !am_cursor.start && !am_cursor.confirm;
    plat_unlock(token);
    bool edit=false;
    if (can_load) {
        library_open(&am_lib,false);
        library_browse(&am_lib,(int)program-1-(int)am_lib.index);
        if (library_confirm(&am_lib,&am_edit,0)==1) {
            int j=library_input(&am_lib,&am_edit.cables);
            am_cursor=(Cursor){.focus=j?j:PINK};
            edit=true;
        } else library_cancel(&am_lib);
    }
    if (mapped) for (int i=0;i<PARAMS;++i) if (values[i]) {
        float prev=control_get(&am_edit,i);
        if (control_cc(&am_edit,i,values[i]-1) && control_get(&am_edit,i)!=prev)
            edit=am_lib.dirty=true;
    }
    if (edit) { am_publish(); am_ui.redraw=true; }
}

static bool am_merge_cc(void) /* locked: apply only fields changed by MIDI */
{
    if (!am_bus.cc_pending) return false;
    if (am_bus.cc_pending&AM_HZ) am_edit.filters.lp_hz=am_bus.cc_hz;
    if (am_bus.cc_pending&AM_PEAK) am_edit.filters.lp_peak=am_bus.cc_peak;
    am_bus.cc_pending=0;
    am_lib.dirty=true;
    return true;
}

static void am_publish(void)
{
    uint32_t token=plat_lock();
    am_merge_cc(); /* a newer audio edit wins even during a UI transaction */
    am_bus.edit=am_edit;
    am_bus.pending=true;
    plat_unlock(token);
}

static void am_stop(uint32_t held) /* locked */
{
    am_bus.read=am_bus.write;
    am_bus.keys=0;
    am_bus.suppress=held;
    am_bus.panic=am_bus.reset_wheel=true;
    am_bus.wheel=0;
}

static uint32_t am_contacts(uint32_t b)
{
    return (plat_keys()&(AM_REC-1)) | ((b&(1u<<B_REC))?AM_REC:0);
}

void app_panic(void)
{
    uint32_t token=plat_lock();
    am_stop(am_contacts(plat_buttons()));
    plat_unlock(token);
}

static void am_scan(uint32_t b,uint32_t keys) /* locked */
{
    uint32_t tap=b&~am_bus.buttons;
    am_bus.buttons=b;
    am_bus.octave=clamp(am_bus.octave+!!(tap&(1u<<B_OCTUP))-!!(tap&(1u<<B_OCTDN)),-4,4);
    if (tap&(1u<<B_PLAY)) { am_stop(keys); return; }
    if (am_bus.saving) { am_bus.suppress=keys; return; }
    am_bus.suppress&=keys;
    keys&=~am_bus.suppress;
    if (keys==am_bus.keys) return;
    if (am_bus.write-am_bus.read==AM_SCANS) {
        ++am_bus.scan_overflows;
        am_stop(keys|am_bus.suppress); /* never lose just a release */
        return;
    }
    am_bus.keys=keys;
    am_bus.scans[am_bus.write++%AM_SCANS]=(AmScan){keys,plat_ticks24(),plat_midi_out_link(),am_bus.octave};
}

void app_tick(void)
{
    uint32_t token=plat_lock(), b=plat_buttons();
    am_scan(b,am_contacts(b));
    plat_unlock(token);
}

static void am_release(unsigned k)
{
    int pitch=am_stream.tx[k];
    if (!pitch) return;
    /* Different octave-at-press keys can own the same external pitch. */
    if (pitch>0) for (unsigned j=0;j<NKEYS;++j) if (j!=k && am_stream.tx[j]==pitch) {
        am_stream.tx[k]=0;
        return;
    }
    if (pitch<0) pitch=-pitch;
    if (!plat_midi_out_room(TO_USB)) { am_stream.tx[k]=(int8_t)-pitch; return; }
    plat_midi_send(0x8008u|((uint32_t)pitch<<16),TO_USB);
    am_stream.tx[k]=0;
    --am_stream.outstanding;
    am_stream.settling=2;
}

static void am_keys(Engine *e,AmScan scan,bool send,float wheel)
{
    uint32_t change=scan.keys^am_held;
    for (unsigned k=0;k<NKEYS;++k) if (change&(1u<<k)) {
        int pitch=(scan.keys&(1u<<k)) ? 53+(int)k+12*scan.octave : -1;
        engine_key(e,k,pitch);
        if (pitch<0) am_release(k);
        else if (send && scan.link==am_stream.link && !am_stream.tx[k]) {
            unsigned j=0;
            while (j<NKEYS && am_stream.tx[j]!=pitch) ++j;
            if (j<NKEYS) { am_stream.tx[k]=(int8_t)pitch; continue; }
            if (plat_midi_out_room(TO_USB)<am_stream.outstanding+2) continue;
            plat_midi_send(0x40009009u|((uint32_t)pitch<<16),TO_USB);
            am_stream.tx[k]=(int8_t)pitch;
            ++am_stream.outstanding;
        }
    }
    am_held=scan.keys;
    engine_manual(e,wheel,(am_held&AM_REC)!=0);
}

static bool am_online(bool host)
{
    int state=plat_usb_host_state();
    if (host) return state==USBH_CONNECTED;
#if defined(PLAT_HOST) || defined(APP_SYSEX)
    return state==USBH_OFF && plat_usb_alive();
#else
    /* plat_usb_alive is only linked with APP_SYSEX on this device base. */
    return state==USBH_OFF && usb.config && !usb.suspended;
#endif
}

/* Pinned unity build: plat_midi_in exposes neither the USB overflow latch
   (which blocks further enqueue) nor UART drops. Poll runs outside render. */
static void am_losses(Engine *e)
{
#if !defined(PLAT_HOST) || defined(AM_TEST_RINGS)
    _Static_assert(MQ==AM_ROOM,"review BSP MIDI rings");
    if (midi_in_overflow) {
        midi_in_overflow=0;
        ++am_stream.faults;
        engine_disconnect(e,e->midi.usb_role);
        am_stream.flush_usb=true;
    }
#if FM1B_TRS
    if (am_stream.drops!=um.drops) {
        am_stream.drops=um.drops;
        ++am_stream.faults;
        engine_disconnect(e,MIDI_TRS);
        am_stream.flush_trs=true;
    }
#endif
#else
    (void)e;
#endif
}

static bool am_receive(Engine *e,bool panic)
{
    uint32_t link=plat_midi_out_link();
    bool online=am_online(am_bus.host);
    bool lost=plat_usb_lost() || am_bus.usb_changed || link!=am_stream.link ||
              (am_stream.online && !online);
    if (lost) {
        memset(am_bus.bank[1],0,sizeof am_bus.bank[1]);
        am_stream.clock_tx=false;
        am_bus.midi.transmit=false; /* never auto-start a newly attached peer */
        am_bus.program=0;
        engine_disconnect(e,e->midi.usb_role);
        midi_usb_select(&e->midi,am_bus.host?MIDI_USB_HOST:MIDI_USB_DEVICE,0);
        am_bus.usb_changed=false;
        am_stream.flush_usb=true;
        am_stream.link=link;
        memset(am_stream.tx,0,sizeof am_stream.tx);
        am_stream.outstanding=am_stream.settling=0;
    }
    am_stream.online=online;
    am_losses(e);
    if (panic) {
        am_bus.transport=am_bus.program=0;
        am_bus.midi.learning=am_bus.mapped=false;
        memset(am_bus.values,0,sizeof am_bus.values);
        memset(am_bus.bank,0,sizeof am_bus.bank);
        engine_panic(e);
        am_held=0;
        am_stream.flush_usb=am_stream.flush_trs=true;
    }
    if (am_stream.settling && plat_midi_out_room(TO_USB)==AM_ROOM) --am_stream.settling;
    if (am_stream.outstanding) for (unsigned k=0;k<NKEYS;++k)
        if (panic || am_stream.tx[k]<0) am_release(k);

    /* A full drain budget does not prove the HAL queue empty. Keep affected
       ports quarantined until the shared ring empties, even across IRQs. */
    for (unsigned i=0;i<ENGINE_PACKETS && e->count<ENGINE_PACKETS;++i) {
        uint32_t packet;
        int port;
        if (!plat_midi_in(&packet,&port)) break;
        if (am_bus.saving) continue;
        if (port==PORT_TRS && !am_stream.flush_trs)
            engine_packet(e,MIDI_TRS,packet,plat_midi_in_t24());
        if (port==PORT_USB && online && !am_stream.flush_usb)
            engine_packet(e,e->midi.usb_role,packet,plat_midi_in_t24());
    }
    if (mi_w==mi_r) am_stream.flush_usb=am_stream.flush_trs=false;
    return online && !lost;
}

static void am_clock(Engine *e,uint32_t first,bool online)
{
    static const unsigned divisions[]={0,6,12,24,48,96};
    PanelMidi *m=&am_bus.midi;
    MidiPort source=m->source==2?e->midi.usb_role:m->source==1?MIDI_TRS:MIDI_LOCAL;
    if (m->channel!=e->midi.channel) {
        memset(am_bus.bank,0,sizeof am_bus.bank);
        am_bus.program=0;
    }
    engine_routing(e,m->channel,source,m->bpm,divisions[m->division]);
    uint8_t cmd=am_bus.transport;
    am_bus.transport=0;
    if (cmd) midi_transport(&e->midi,cmd,0,first);
    /* Never forward received clock or spend room owed to key releases. */
    bool run=online && m->transmit && !m->source && e->midi.clock.running;
    if (online && run!=am_stream.clock_tx && plat_midi_out_room(TO_USB)>am_stream.outstanding) {
        plat_midi_send(!run?0xfc0f:cmd==0xfb?0xfb0f:0xfa0f,TO_USB);
        am_stream.clock_tx=run;
        am_stream.settling=2;
    }
}

void app_render(int32_t *lr,uint32_t frames,uint32_t master)
{
    uint32_t now=plat_ticks24();
    Engine *e=&am_audio;
    uint32_t token=plat_lock();
    bool panic=am_bus.panic;
    e->voice.analog=am_bus.analog;
    float wheel=am_bus.wheel;
    am_bus.manual_pending=false;
    am_bus.panic=false;
    unsigned n=0;
    while (n<AM_BATCH && n<frames && am_bus.read!=am_bus.write)
        am_batch[n++]=am_bus.scans[am_bus.read++%AM_SCANS];
    plat_unlock(token);
    bool send=am_receive(e,panic);
    if (am_bus.saving) { memset(lr,0,2*frames*sizeof *lr); return; }
    if (am_bus.pending) {
        engine_sound(e,&am_bus.edit);
        am_bus.pending=false;
    }
    engine_manual(e,wheel,(am_held&AM_REC)!=0);
    /* Timestamp relative to the preceding DMA boundary. A fixed block of
       latency retains offsets for messages received during that interval. */
    uint32_t first=now-frames*544u;
    am_clock(e,first,send);
    uint32_t prior_ticks=e->master_ticks;
    float hz=e->target.filters.lp_hz, peak=e->target.filters.lp_peak;
    const int32_t *in=am_bus.esp && send?plat_usb_audio_in():0;
    /* Round local scans to a 16-frame grid; even a down/up pair with
       identical timestamps must run the envelopes between transitions. */
    unsigned at=0, step=frames>=16*n?16:1;
    for (unsigned i=0;i<n;++i) {
        unsigned end=at+(i?step:0), last=frames-(n-i)*step;
        uint32_t dt=am_batch[i].at-first;
        if (dt<0x80000000u) while (end+step<=last && end*544u<dt) end+=step;
        if (end>at) engine_render(e,lr+2*at,in?in+2*at:0,end-at,master,first+at*544u);
        am_keys(e,am_batch[i],send,wheel);
        at=end;
    }
    engine_render(e,lr+2*at,in?in+2*at:0,frames-at,master,first+at*544u);
    MidiClock *clock=&e->midi.clock;
    am_bus.midi.running=clock->running;
    am_bus.midi.locked=clock->locked;
    am_bus.midi.lost=clock->lost;
    am_bus.midi.tempo=clock->period_t24?(60000000u+clock->period_t24/2)/clock->period_t24:0;
    if (send && am_stream.clock_tx && prior_ticks!=e->master_ticks &&
        plat_midi_out_room(TO_USB)>am_stream.outstanding) plat_midi_send(0xf80f,TO_USB);
    if (hz!=e->target.filters.lp_hz) {
        am_bus.cc_hz=e->target.filters.lp_hz;
        am_bus.cc_pending|=AM_HZ;
    }
    if (peak!=e->target.filters.lp_peak) {
        am_bus.cc_peak=e->target.filters.lp_peak;
        am_bus.cc_pending|=AM_PEAK;
    }
    am_bus.gate=e->voice.gate;
    am_bus.active=e->voice.gate || e->midi.clock.running || e->fade || e->pending ||
                  e->count || e->voice.b.gate || e->voice.b.wait || e->voice.b.value>0;
    for (unsigned i=0;i<frames;++i) {
        int32_t x=lr[i*2];
        if (x>8 || x< -8) am_bus.active=true;
        if (i+216>=frames) am_bus.scope[i+216-frames]=(int16_t)(x/256);
    }
    uint32_t elapsed=plat_ticks24()-now;
    if (elapsed>am_bus.peak_ticks) am_bus.peak_ticks=elapsed;
    if (elapsed>=frames*544u) ++am_bus.overruns;
}

static uint32_t am_word(const uint8_t *p)
{
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}

static uint32_t am_crc(const uint8_t *p,unsigned n)
{
#if defined(PLAT_HOST) && !defined(ST_MAGIC)
    uint32_t crc=0xffffffffu;
    while (n--) {
        crc^=*p++;
        for (unsigned bit=0;bit<8;++bit) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc;
#else
    return st_crc32(p,n);
#endif
}

static bool am_blank(const uint8_t *p,unsigned n)
{
    while (n--) if (*p++!=255) return false;
    return true;
}

/* storage.c accepts a valid winning copy even when the next erase target
   belongs to someone else. Inspect BOTH, including the complete commit page.
   A negative load alone is never permission to write. */
static uint32_t am_next_sector,am_previous_seq;

/* Invoked inside the staged BSP store after it reselects an A/B copy. A
   transient read failure must never redirect an erase to the winning copy. */
int am_store_authorized(uint32_t obj,uint32_t base,uint32_t previous)
{
    return obj==OBJ_BANK && am_bus.saving && base==am_next_sector &&
           previous==am_previous_seq && previous<0xfffffffeu;
}

static bool am_store(bool boot,const uint8_t *candidate)
{
    int size=plat_store_size(OBJ_BANK);
    int len=plat_store_load(OBJ_BANK,am_verify,BANK_BYTES);
    bool empty=size==-1 && len==-1;
    if (!empty && (size!=BANK_BYTES || len!=BANK_BYTES ||
        !bank_decode(boot?&am_lib.bank:&am_check,am_verify,BANK_BYTES))) return false;
    if (am_bus.saving) {
        if (empty || memcmp(am_verify,candidate,BANK_BYTES)) return false;
    } else if (!boot) {
        /* Don't replace a bank changed since boot. A retry of exactly the
           same bytes after a readback fault is safe. */
        if (empty) memset(&am_check,0,sizeof am_check);
        if (memcmp(&am_lib.bank,&am_check,sizeof am_check) &&
            (empty || memcmp(am_verify,candidate,BANK_BYTES))) return false;
    }
    uint32_t latest=0,next=AM_BANK_BASE;
    bool matches=false;
    for (unsigned n=0;n<2;++n) {
        uint32_t off=AM_BANK_BASE+n*4096u;
        const uint8_t *sector=plat_data(off);
        if (!sector) return false;
#if !defined(PLAT_HOST) || defined(ST_MAGIC)
        /* Fail closed if XIP and the store's independent read path disagree. */
        static PLAT_POOL uint8_t copy[4096];
        if (st_read(off,copy,sizeof copy) || memcmp(copy,sector,sizeof copy)) return false;
        sector=copy;
#endif
        if (am_blank(sector,4096)) continue;
        uint32_t seq=am_word(sector+8);
        if (empty || am_word(sector)!=0x30583058u || am_word(sector+4)!=(OBJ_BANK|(n<<16)) ||
            !seq || seq==0xffffffffu || seq==latest || am_word(sector+12)!=BANK_BYTES ||
            !am_blank(sector+20,8) || am_word(sector+28)!=am_crc(sector,28) ||
            !am_blank(sector+32,224) || am_word(sector+16)!=am_crc(sector+256,BANK_BYTES) ||
            !bank_decode(&am_check,sector+256,BANK_BYTES) ||
            !am_blank(sector+256+BANK_BYTES,4096-256-BANK_BYTES)) return false;
        if (seq>latest) {
            latest=seq;
            next=AM_BANK_BASE+(1u-n)*4096u;
            matches=!memcmp(sector+256,am_verify,BANK_BYTES);
        }
    }
#if defined(PLAT_HOST) && !defined(ST_MAGIC)
    /* Upstream simulator keeps its object store separate from data_area. */
    if (!latest) return true;
#endif
    if (!boot && !am_bus.saving) {
        if (latest>=0xfffffffeu) return false;
        am_previous_seq=latest;
        am_next_sector=next;
    }
    return empty || matches;
}

static bool am_busy(void) /* locked */
{
    if (mi_w!=mi_r) return true; /* pinned device and simulator ingress */
#if !defined(PLAT_HOST) || defined(AM_TEST_RINGS)
    if (midi_in_overflow) return true;
#endif
    return am_bus.active || am_bus.keys || am_contacts(plat_buttons()) ||
           am_bus.read!=am_bus.write || am_bus.panic || am_bus.saving ||
           am_bus.pending || am_bus.cc_pending || am_bus.usb_changed ||
           am_stream.outstanding || am_stream.clock_tx || am_bus.manual_pending ||
           am_bus.transport || am_bus.program || am_bus.mapped;
}

static bool am_persist(const uint8_t *bytes)
{
    uint32_t token=plat_lock();
    bool busy=am_busy();
    plat_unlock(token);
    if (busy || am_ui.blocked) return false;
    if (!am_store(false,bytes)) { am_ui.blocked=true; return false; }
    /* A scan, CC, scheduled packet or sounding block could have arrived
       during validation. Claim silence atomically, never lock across flash. */
    token=plat_lock();
    busy=am_busy();
    if (!busy) am_bus.saving=true;
    plat_unlock(token);
    if (busy) return false;
    bool ok=plat_store_save(OBJ_BANK,bytes,BANK_BYTES)==0 && am_store(false,bytes);
    token=plat_lock();
    am_bus.suppress=am_contacts(plat_buttons());
    am_stream.flush_usb=am_stream.flush_trs=mi_w!=mi_r;
    am_bus.saving=false;
    plat_unlock(token);
    return ok;
}

void app_init(void)
{
    /* A simulator warm reboot keeps static RAM. Reset the UI, engine handoff
       and library before reading the backing store, including on read failure. */
    uint32_t token=plat_lock();
    memset(&am_bus,0,sizeof am_bus);
    plat_unlock(token);
    memset(&am_stream,0,sizeof am_stream);
    am_stream.link=plat_midi_out_link();
    am_stream.online=am_online(false);
    memset(&am_ui,0,sizeof am_ui);
    am_ui.analog=(Analog){65,40,55};
    memset(&am_lib,0,sizeof am_lib);
    /* The device still displays app_splash. Keep its transfer shadow. */
    am_held=0;
    engine_init(&am_audio,24000000.f/544);
    am_audio.performance=am_perform;
    am_bus.midi.bpm=120;
    am_edit=initial_sound();
    am_cursor=(Cursor){.focus=PINK};
    am_ui.redraw=true;
    am_ui.boot_pending=true;
    am_ui.blocked=!am_store(true,0);
    /* Own the USB playback route even when ESP is off: no implicit monitor. */
    plat_usb_audio_route(1);
}

static void am_switch_usb(void)
{
    /* usb_host_switch discards the old output ring. Require key-up, no
       unsent offs and two empty-ring observations before accepting SEL. */
    uint32_t token=plat_lock();
    if (am_stream.outstanding || am_stream.clock_tx || am_stream.settling || am_bus.read!=am_bus.write ||
        am_bus.keys || am_bus.usb_changed || (plat_usb_host_state()!=USBH_OFF)!=am_ui.host) {
        plat_unlock(token);
        return;
    }
    am_ui.host=!am_ui.host;
    am_ui.esp=false;
    am_bus.esp=false;
    am_bus.host=am_ui.host;
    am_bus.usb_changed=true;
    plat_unlock(token);
    plat_usb_host(am_ui.host);
}

static void am_skip_intro(void)
{
    if (!am_ui.intro) return;
    am_ui.intro=false;
    am_ui.strips=0;
    am_ui.redraw=true;
}

static void am_pair(int first)
{
    am_ui.module=first+(am_ui.page==AM_MODULE && am_ui.module==first);
    am_ui.page=AM_MODULE;
    am_ui.focus=0;
}

#define AM_TAP(k) ((tap&(1u<<(k)))!=0)
void app_input_only(void)
{
    am_remote();
    uint32_t token=plat_lock();
    uint32_t b=plat_buttons(), tap=b&~am_ui.buttons, keys=am_contacts(b);
    am_scan(b,keys);
    am_ui.octave=am_bus.octave;
    bool event=am_merge_cc() || b!=am_ui.buttons || keys!=am_ui.keys || am_bus.reset_wheel;
    plat_unlock(token);
    int d[NE];
    am_ui.buttons=b;
    am_ui.keys=keys;
    for (int i=0;i<NE;++i) {
        d[i]=clamp(plat_enc(i),-2048,2048);
        if (d[i]) event=true;
    }
    if (!event) return;
    am_skip_intro();
    am_ui.redraw=true;
    if (am_ui.page==AM_PATCH && !am_lib.open) am_ui.wheel=clamp(am_ui.wheel+d[EN_K4]*5,-100,100);
    token=plat_lock();
    if (am_bus.reset_wheel) { am_ui.wheel=0; am_bus.reset_wheel=false; }
    float wheel=am_ui.wheel*.05f;
    if (wheel!=am_bus.wheel) { am_bus.manual_pending=true; am_bus.wheel=wheel; }
    plat_unlock(token);
    if (AM_TAP(B_PLAY)) return;
    if (am_ui.page==AM_ANALOG && !am_lib.open && !AM_TAP(B_HOME) &&
        !AM_TAP(B_SAVE) && !AM_TAP(B_ARP) && !d[EN_PRESET]) {
        if (AM_TAP(B_FX) || AM_TAP(B_GLO)) { am_ui.page=AM_SETUP; return; }
        if (AM_TAP(B_SEL)) am_ui.colored=!am_ui.colored;
        Analog *a=&am_ui.analog;
        a->character=clamp(a->character+d[EN_K1]*5,0,100);
        a->drive=clamp(a->drive+d[EN_K2]*5,0,100);
        a->drift=clamp(a->drift+d[EN_K3]*5,0,100);
        if (d[EN_K4]) am_ui.travel=d[EN_K4]>0;
        token=plat_lock(); am_bus.analog=am_ui.colored?*a:(Analog){0}; plat_unlock(token);
        return;
    }
    if (am_ui.page==AM_MIDI && !am_lib.open) {
        token=plat_lock();
        PanelMidi *m=&am_bus.midi;
        if (AM_TAP(B_HOME) || AM_TAP(B_GLO) || AM_TAP(B_SAVE) || AM_TAP(B_ARP) || d[EN_PRESET]) {
            m->learning=false;
            plat_unlock(token);
            if (AM_TAP(B_GLO)) { am_ui.page=AM_SETUP; return; }
        } else {
            m->channel=clamp(m->channel+d[EN_K1],0,16);
            m->source=clamp(m->source+d[EN_K2],0,2);
            if (m->source) { m->transmit=false; am_bus.transport=0; }
            else {
                m->bpm=clamp(m->bpm+d[EN_K3],20,300);
                if (AM_TAP(B_SEL)) am_bus.transport=m->running?0xfc:0xfa;
                if (AM_TAP(B_REC) && !m->running) am_bus.transport=0xfb;
                if (AM_TAP(B_ENV) && !m->running) m->transmit=!m->transmit;
            }
            m->division=clamp(m->division+d[EN_K4],0,5);
            if (d[EN_SELECT]) {
                m->target=(m->target+PARAMS+d[EN_SELECT]%PARAMS)%PARAMS;
                m->learning=false;
            }
            if (AM_TAP(B_EDIT)) m->learning=!m->learning;
            if (AM_TAP(B_LFO)) { am_bus.mapping[m->target]=0; m->learning=false; }
            if (AM_TAP(B_FX)) { m->programs=!m->programs; am_bus.program=0; }
            plat_unlock(token);
            return;
        }
    }
    if (AM_TAP(B_HOME)) {
        if (am_lib.open && am_lib.wiring) library_trace(&am_lib,0,true);
        else if (am_lib.open) library_cancel(&am_lib);
        else if (am_cursor.start || am_cursor.confirm) operate(&am_cursor,&am_edit.cables,CANCEL);
        else am_ui.page=AM_FILTER;
        return;
    }
    if (AM_TAP(B_SAVE) || AM_TAP(B_ARP) || (d[EN_PRESET] && !am_lib.open)) {
        operate(&am_cursor,&am_edit.cables,CANCEL);
        library_open(&am_lib,AM_TAP(B_SAVE));
    }
    if (am_lib.open) {
        library_group(&am_lib,d[EN_ALGO]);
        library_browse(&am_lib,d[EN_PRESET]);
        library_trace(&am_lib,d[EN_SELECT],AM_TAP(B_SEQ));
        if (AM_TAP(B_LFO)) library_isolate(&am_lib);
        library_name(&am_lib,d[EN_K1],d[EN_K2]);
        if (AM_TAP(B_SEL) && library_confirm(&am_lib,&am_edit,am_persist)==1) {
            int input=library_input(&am_lib,&am_edit.cables);
            am_cursor=(Cursor){.focus=input?input:PINK};
            am_ui.page=AM_PATCH;
            am_publish();
        }
        return;
    }
    bool was_patch=am_ui.page==AM_PATCH;
    if (AM_TAP(B_GLO) && am_ui.page==AM_SETUP) { am_ui.page=AM_MIDI; return; }
    if (AM_TAP(B_GLO)) am_ui.page=AM_SETUP;
    else if (AM_TAP(B_SEQ)) am_ui.page=AM_PATCH;
    else if (AM_TAP(B_ENV)) am_pair(4);
    else if (AM_TAP(B_EDIT) && (am_ui.page==AM_FILTER || am_ui.page==AM_MODULE)) am_pair(0);
    else if (AM_TAP(B_LFO) && !was_patch) am_pair(6);
    else if (AM_TAP(B_SEL) && (am_ui.page==AM_FILTER || am_ui.page==AM_MODULE)) {
        am_ui.page=AM_PATCH;
        return;
    }
    else if (d[EN_ALGO]) {
        am_ui.page=AM_MODULE;
        am_ui.module=(am_ui.module+PAGES+d[EN_ALGO]%PAGES)%PAGES;
    }
    if (am_ui.page!=AM_PATCH) operate(&am_cursor,&am_edit.cables,CANCEL);
    bool edit=false;
    if (am_ui.page==AM_SETUP) {
        if (AM_TAP(B_FX)) { am_ui.page=AM_ANALOG; return; }
        if (AM_TAP(B_SEL)) am_switch_usb();
        if (AM_TAP(B_EDIT) && !am_ui.host) {
            am_ui.esp=!am_ui.esp;
            token=plat_lock(); am_bus.esp=am_ui.esp; plat_unlock(token);
        }
    } else if (am_ui.page==AM_PATCH) {
        focus_jack(&am_cursor,bay_move(am_cursor.focus,d[EN_SELECT],d[EN_K1]));
        if (d[EN_K2] && !am_cursor.start) {
            int connected[KEY_CV], count=0,current=-1;
            for (int i=1;i<KEY_CV;++i) if (am_edit.cables.from[i]) {
                if (i==am_cursor.focus) current=count;
                connected[count++]=i;
            }
            if (count) {
                if (current<0 && d[EN_K2]<0) current=0;
                int next=(current+d[EN_K2]%count+count)%count;
                focus_jack(&am_cursor,connected[next]);
            }
        }
        if (AM_TAP(B_LFO)) am_cursor.trace=!am_cursor.trace;
        if (AM_TAP(B_SEL)) edit=operate(&am_cursor,&am_edit.cables,SELECT_JACK);
        else if (AM_TAP(B_EDIT)) edit=operate(&am_cursor,&am_edit.cables,PULL);
        else if (AM_TAP(B_FX)) edit=operate(&am_cursor,&am_edit.cables,UNDO);
        else if (AM_TAP(B_SEQ) && was_patch && am_cursor.confirm!=-1)
            edit=operate(&am_cursor,&am_edit.cables,CLEAR);
    } else {
        for (int k=0;k<4;++k) if (d[EN_K1+k]) {
            bool fine=(b&(1u<<B_FX))!=0;
            int id=am_ui.page==AM_FILTER?HP_FREQ+k:4*am_ui.module+k;
            control_turn(&am_edit,id,d[EN_K1+k],fine,am_ui.travel);
            am_ui.focus=1+k;
            edit=true;
        }
    }
    if (edit) { am_publish(); am_lib.dirty=true; }
}
#undef AM_TAP

static void am_draw(void)
{
    if (am_lib.open) library_draw(am_frame,&am_lib);
    else if (am_ui.page==AM_PATCH) bay_draw(am_frame,0,0,240,240,&am_cursor,&am_edit.cables,am_bus.gate);
    else if (am_ui.page==AM_FILTER) panel_draw(am_frame,0,0,240,240,PANEL_BENCH,&am_edit.filters);
    else if (am_ui.page==AM_ANALOG)
        analog_draw(am_frame,am_ui.analog,am_ui.colored,am_ui.travel,am_edit.filters.model);
    else if (am_ui.page==AM_MIDI) {
        uint32_t token=plat_lock();
        PanelMidi m=am_bus.midi;
        m.cc=am_bus.mapping[m.target];
        plat_unlock(token);
        PanelKnob k;
        control_readout(&am_edit,m.target,&k);
        const char *group=m.target<HP_FREQ?pages[m.target/4]:m.target<LP_FREQ?"HIGH PASS":"LOW PASS";
        midi_draw(am_frame,&m,group,k.name);
    } else if (am_ui.page==AM_SETUP)
        setup_draw(am_frame,am_ui.host,plat_usb_host_state()==USBH_CONNECTED,am_ui.esp,
                   am_ui.blocked,am_bus.peak_ticks,am_bus.overruns);
    else {
        PanelKnob controls[4];
        static int16_t copy[216];
        static float scope[216];
        uint32_t token=plat_lock();
        for (unsigned i=0;i<216;++i) copy[i]=am_bus.scope[i];
        plat_unlock(token);
        for (unsigned i=0;i<216;++i) scope[i]=copy[i]*(1.f/32768);
        for (int k=0;k<4;++k) control_readout(&am_edit,4*am_ui.module+k,&controls[k]);
        module_draw(am_frame,pages[am_ui.module],controls,am_ui.focus,scope,am_bus.gate);
    }
    am_ui.redraw=false;
    am_ui.trace_gate=am_bus.gate;
    am_ui.last_draw=plat_ms();
}

static uint16_t am_wire(uint16_t word)
{
    return (uint16_t)((word>>8)|(word<<8));
}

/* One dirty rectangle per four scanlines. The sweep and moving lead can be
   far apart vertically; never stream the static faceplate between them. */
static void am_intro_frame(uint32_t elapsed)
{
    /* Draw the settled frame once, then hold it without further LCD work. */
    unsigned frame=elapsed>=STARTUP_MS ? (STARTUP_MS+STARTUP_FRAME_MS-1)/STARTUP_FRAME_MS
                                      : elapsed/STARTUP_FRAME_MS;
    if (frame==am_ui.intro_frame) return;
    am_ui.intro_frame=frame;
    startup_draw(am_frame,elapsed);
    for (unsigned y=0;y<240;y+=AM_BOOT_ROWS) {
        unsigned left=240,right=0;
        for (unsigned j=0;j<AM_BOOT_ROWS;++j) {
            unsigned at=(y+j)*240;
            for (unsigned x=0;x<240;++x) {
                if (am_wire(am_frame[at+x])==am_sent[at+x]) continue;
                if (x<left) left=x;
                if (x>=right) right=x+1;
            }
        }
        if (!right) continue;
        /* Even widths keep the DMA rows word aligned. */
        left&=~1u;
        right=(right+1u)&~1u;
        lcd_sync();
        unsigned n=0;
        for (unsigned j=0;j<AM_BOOT_ROWS;++j) {
            unsigned at=(y+j)*240;
            for (unsigned x=left;x<right;++x)
                am_window[n++]=am_sent[at+x]=am_wire(am_frame[at+x]);
        }
        lcd_blit(left,y,right-left,AM_BOOT_ROWS,am_window);
    }
}

void app_frame(void)
{
    app_input_only();
    if (am_ui.intro) {
        uint32_t elapsed=plat_ms()-am_ui.started;
        if (am_bus.gate || elapsed>=STARTUP_TOTAL_MS) am_skip_intro();
        else { am_intro_frame(elapsed); return; }
    }
    if (!am_ui.strips && (am_ui.redraw || am_bus.gate!=am_ui.trace_gate ||
        (am_ui.page>=AM_MODULE && !am_lib.open && plat_ms()-am_ui.last_draw>=100))) {
        am_draw();
        am_ui.strips=(1u<<AM_ROWS)-1;
    }
    /* At most four 8-row transfers per frame, <10.3 ms wire time at 12 MHz.
       The shadow also owns DMA bytes until lcd_sync. No screen work in ISR. */
    unsigned sent=0;
    for (unsigned row=0;row<AM_ROWS && sent<4;++row) {
        if (!(am_ui.strips&(1u<<row))) continue;
        am_ui.strips&=~(1u<<row);
        unsigned at=row*AM_STRIP*240;
        bool different=false;
        for (unsigned i=at;i<at+AM_STRIP*240;++i) {
            if (am_sent[i]!=am_wire(am_frame[i])) { different=true; break; }
        }
        if (!different) continue;
        lcd_sync();
        for (unsigned i=at;i<at+AM_STRIP*240;++i) {
            am_sent[i]=am_wire(am_frame[i]);
        }
        lcd_blit(0,row*AM_STRIP,240,AM_STRIP,am_sent+at);
        ++sent;
    }
}

void app_splash(void)
{
    /* Initial paint precedes the millisecond interrupt. TIMER4 is live. */
    startup_draw(am_frame,0);
    for (unsigned y=0;y<240;y+=AM_STRIP) {
        unsigned off=y*240;
        for (unsigned i=off;i<off+AM_STRIP*240;++i) {
            am_sent[i]=am_wire(am_frame[i]);
        }
        lcd_blit(0,y,240,AM_STRIP,am_sent+off);
    }
    lcd_sync();
    am_splash_at=plat_ticks24();
}

#if !defined(PLAT_HOST) || defined(AM_TEST_RINGS)
/* Called on the main thread in the platform's existing 400 ms settling
   interval, after the boot chords. Keep the deadline and interrupt work
   independent of drawing. Do not consume any encoder or button actions. */
static void am_boot_wait(uint32_t ms)
{
    uint32_t start=plat_ticks24(), age=(start-am_splash_at)/AM_BOOT_TICKS;
    am_ui.started=plat_ms()-age;
    /* An intervening calibration or crash screen invalidates the shadow. */
    if (age>=STARTUP_MS) am_ui.boot_pending=false;
    uint32_t dt;
    while ((dt=plat_ticks24()-start)<ms*AM_BOOT_TICKS) {
        if (!am_ui.boot_pending) continue;
        uint32_t elapsed=age+dt/AM_BOOT_TICKS;
        if (am_bus.keys || am_bus.gate || am_bus.buttons || elapsed>=STARTUP_MS) {
            am_ui.boot_pending=false;
            continue;
        }
        am_intro_frame(elapsed);
    }
    lcd_sync();
}
#endif

void app_ui_init(void)
{
    am_ui.intro=am_ui.boot_pending && !am_bus.gate && !am_bus.keys;
#ifdef PLAT_HOST
    /* plat_host clears the LCD after app_init and has no hardware wait. */
    if (am_ui.intro && !am_ui.intro_frame) {
        app_splash();
        am_ui.started=plat_ms();
    }
#endif
    if (!am_ui.intro) {
        lcd_sync();
        memset(am_sent,0,sizeof am_sent);
    }
    am_ui.boot_pending=false;
    am_ui.strips=0;
    am_ui.redraw=true;
    app_frame();
}
void app_say(const char *a,const char *b) { plat_log(a); plat_log(b); }

#ifdef PLAT_HOST
int app_expect(const char *what,int *got)
{
    if (!strcmp(what,"note")) *got=am_audio.note;
    else if (!strcmp(what,"preset")) *got=(int)am_lib.index;
    else if (!strcmp(what,"dirty")) *got=am_lib.dirty;
    else if (!strcmp(what,"open")) *got=am_lib.open;
    else if (!strcmp(what,"preview")) *got=am_lib.open && am_lib.wiring;
    else if (!strcmp(what,"isolated")) *got=am_lib.open && am_lib.wiring && am_lib.isolate;
    else if (!strcmp(what,"focus")) *got=am_cursor.focus;
    else if (!strcmp(what,"intro")) *got=am_ui.intro;
    else if (!strcmp(what,"module")) *got=am_ui.page==AM_MODULE?am_ui.module:-1;
    else if (!strcmp(what,"patches")) {
        *got=0;
        for (int i=1;i<KEY_CV;++i) *got+=am_audio.target.cables.from[i]!=0;
    } else return 0;
    return 1;
}
#endif
