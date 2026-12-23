/* Spies below loader.c's flash hooks. The BSP model counts even failed
 * operations in op_index; a blocked probe may never reach flash_op. */
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
typedef int fl_saved_t;
static uint32_t part, bad_part, bad_window;
static long probes, bad_probe;
static int busy, corrupt_verify, begins, ends;

static uint32_t fl_jedec_ram(void)
{
    assert(!busy);
    if (++probes == bad_probe || (bad_window && w_lo == bad_window))
        return bad_part;
    return part;
}

static int fl_read_ram(uint32_t off, uint8_t *p, uint32_t n)
{
    assert(!busy && off < NOR_SIZE && n <= NOR_SIZE - off);
    memcpy(p, nor + off, n);
    if (corrupt_verify && n_prog && n == 4096) {
        ((uint8_t *)p)[0] ^= 1;
        corrupt_verify = 0;
    }
    return 0;
}

static int fl_erase4k_ram(uint32_t off, uint32_t *took)
{
    assert(!busy);
    return flash_op(OP_ERASE, off, 0, 4096);
}

static int fl_prog_ram(uint32_t off, const uint8_t *p, uint32_t n, uint32_t *took)
{
    assert(!busy);
    return flash_op(OP_PROG, off, p, n);
}

static int fl_erase4k_begin_ram(uint32_t off, fl_saved_t *s, uint32_t *issued)
{
    assert(!busy);
    int rc = flash_op(OP_ERASE_BEGIN, off, 0, 4096);
    if (!rc) {
        begins++;
        busy = 1;
    }
    return rc;
}

static int fl_erase4k_end_ram(const fl_saved_t *s, uint32_t issued, uint32_t *took)
{
    assert(busy);
    busy = 0;
    ends++;
    return 0;
}

static void fm1_updata_parm_clear(void)
{
    in_finish = 1;
    memcpy(snap, nor, sizeof nor);
}
