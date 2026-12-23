/* SPDX-License-Identifier: MPL-2.0
 * AMASS-20 overlay, inserted into the RAM loader after fm1_flash.h.
 * One observed part per loader boot. Never reopen on a host retry. */
#if defined(FM1B_FLASH_JEDEC_OK) || defined(FM1B_FLASH_OK_H)
#error "Expected the pinned fm1-base flash policy, without overrides"
#endif
#include "../../device/fm1_flash_ok.h"

static uint32_t ldr_part;
static uint8_t ldr_blocked;

static int ldr_flash_known(void)
{
    uint32_t id;
    if (ldr_blocked)
        return 0;
    /* Interrupts off; one read, not a call inside the two-use macro.
     * fl_enter failure returns zero. Never probe between erase begin/end. */
    id = fl_jedec_ram();
    if (!FM1B_FLASH_JEDEC_OK(id) || (ldr_part && id != ldr_part)) {
        ldr_blocked = 1;
        return 0;
    }
    ldr_part = id;
    return 1;
}
