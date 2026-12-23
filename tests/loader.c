#include "model.inc"

int app_gate(uint32_t input);
static const uint32_t puya = 0x856014u, uc = 0xB36014u;
static const uint32_t old_end = 0x99000u; /* larger installed slot; clear through data window */
static int scr_state, errors, done, resets;
static struct { int ota_req; } usb;

static void scr_lines(const char *heading, const char *reason, uint32_t warn)
{
    assert(!strcmp(heading, "STOPPED") && !strcmp(reason, "FLASH ID ERROR") && warn);
    errors++;
}
static void ldr_screen_progress(uint32_t n, uint32_t total) {}
static void ldr_screen_done(void) { done++; }
static void fm1_delay_ms(uint32_t ms) {}
static void usb_detach(void) {}
static void fm1_core_reset(void) { resets++; }

static void dispatch(int fast)
{
    ldr_fast_on = (uint8_t)fast;
    usb.ota_req = 1;
    do {
#include "dispatch.inc"
    } while (0);
    assert(!usb.ota_req);
}

static void boot(uint32_t id)
{
    assert(!busy && begins == ends && !ldr_er_on && !w_hi);
    ldr_part = ldr_blocked = 0; /* loader startup zeroes BSS */
    probes = bad_probe = bad_part = bad_window = corrupt_verify = begins = ends = 0;
    scr_state = errors = done = resets = in_finish = rx_full = 0;
    part = id;
    begin("JEDEC");
}

static void unknown(uint32_t id, int fast)
{
    assert(app_gate(id) == 0);
    boot(id);
    assert(run(fast) == -50 && ldr_blocked && probes == 1);
    part = puya; /* transient failure cannot turn into a permit on retry */
    assert(run(!fast) == -50 && probes == 1);
    assert(!h_reads && !op_index && !in_finish && same(0, NOR_SIZE));
}

static void session(uint32_t id, int fast)
{
    assert(app_gate(id) == 1);
    boot(id);
    assert(run(fast) == 0 && !ldr_blocked && ldr_part == id);
    assert(n_erase && n_prog && (begins > 0) == fast && ends == begins);
    assert(probes == op_index + 2); /* head, each mutation, pre-finish */
    check_final(APP_HI, old_end);
    assert(!fails && !violations);
    long count = probes;
    memcpy(nor, before, NOR_SIZE);

    /* Reject the slot's first erase, first app erase (async in fast),
     * first page, pre-finish and each record action. Stock record kill is
     * followed by staging erase; slot clear already erased REC_XDATA0. */
    long first_app = 2 + ((old_end - APP_HI) >> 12);
    long points[] = {2, first_app, first_app + 1, count - 2, count - 1, count};
    for (unsigned i = 0; i < sizeof points / sizeof *points; i++) {
        boot(id);
        bad_probe = points[i];
        bad_part = i == 1 ? (id == uc ? puya : uc) : 0;
        assert(run(fast) < 0 && ldr_blocked && probes == bad_probe);
        long allowed = bad_probe - 2 - (bad_probe > count - 2);
        assert(op_index == allowed && !busy && begins == ends && !w_hi);
        assert(in_finish == (bad_probe > count - 2));
        assert(run(!fast) < 0 && op_index == allowed);
        check_recovery();
        assert(!fails && !violations);
        memcpy(nor, before, NOR_SIZE);
    }

    /* Force byte-verify failure and lose JEDEC on retry erase. */
    boot(id);
    corrupt_verify = 1;
    bad_probe = first_app + 17;
    assert(run(fast) == -9 && ldr_blocked && !corrupt_verify);
    assert(n_prog == 16 && op_index == bad_probe - 2 && begins == fast);
    check_recovery();
    assert(!fails && !violations);
    /* Power-on resume, still bad: preserve the interrupted flash exactly. */
    memcpy(snap, nor, NOR_SIZE);
    boot(0);
    assert(run(fast) < 0 && !op_index && !memcmp(snap, nor, NOR_SIZE));
    boot(id);
    assert(run(fast) == 0);
    check_final(APP_HI, old_end);
    assert(!fails && !violations);
    memcpy(nor, before, NOR_SIZE);
    printf("%06x %s: slot, app, retries, records, resume passed (%ld probes)\n",
           id, fast ? "fast" : "classic", count);
}

/* Resource errors are normally nonfatal. A rejected JEDEC read must stop
 * both the protocol's finish and the outer DONE/reset branch. */
static void resources(int fast)
{
    pkg_t p = pkg_default();
    p.res_base = RES_BASE;
    p.res_len = 4096;
    p.x_n = 1;
    p.x_base[0] = LDR_X1_LO;
    p.x_len[0] = 4096;
    pkg_build(&p);
    for (int i = 0; i < 2; i++) {
        boot(uc);
        bad_window = i ? LDR_X1_LO : RES_BASE;
        dispatch(fast);
        assert(ldr_blocked && !w_hi && app_is_pkg() && !in_finish);
        assert(same(bad_window, bad_window + 4096) && rec_valid(OTA_RES));
        long ops = op_index;
        dispatch(!fast);
        assert(op_index == ops && scr_state == 3 && errors == 1 && !done && !resets);
        memcpy(nor, before, NOR_SIZE);
    }
    boot(uc);
    dispatch(fast);
    assert(!errors && done == 1 && resets == 1 && !violations);
    assert(app_is_pkg() && res_whole() && x_whole(0) && !rec_valid(OTA_RES));
    memcpy(nor, before, NOR_SIZE);
}

int main(void)
{
    dev_init(old_end - LDR_APP_LO, old_end);
    pkg_t p = pkg_default();
    for (int fast = 0; fast <= 1; fast++) {
        pkg_build(&p);
        unknown(0, fast); /* failed fl_enter */
        unknown(0xffffffu, fast);
        unknown(UINT32_MAX, fast);
        unknown(0xef6014u, fast);
        for (unsigned i = 0; i < 32; i++) {
            unknown(puya ^ (1u << i), fast);
            unknown(uc ^ (1u << i), fast);
        }
        session(puya, fast);
        session(uc, fast);
        resources(fast);
    }
    p.fl_size++; /* non-sector package forces fast -> classic re-entry */
    pkg_build(&p);
    boot(puya);
    bad_probe = 2;
    assert(run(1) == -50 && probes == 2 && h_reads && !op_index && same(0, NOR_SIZE));
    puts("Resource windows, error/DONE dispatch and fast fallback passed");
    puts("App gates + loader: 68 negative inputs per protocol, zero mutations");
    return 0;
}
