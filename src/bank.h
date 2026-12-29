#ifndef AMASS20_BANK_H
#define AMASS20_BANK_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "voice.h"

enum {
    BANK_SLOTS=16, BANK_NAME_MAX=15, BANK_RECORD_BYTES=168,
    BANK_SLOT_BYTES=BANK_NAME_MAX+1+BANK_RECORD_BYTES,
    BANK_BYTES=8+BANK_SLOTS*BANK_SLOT_BYTES+4
};

/* Zero-initialize for an empty bank. Private slot contents; persist via encode.
   Single owner, outside audio. Keep wire buffers separate from the Bank.
   On failure all outputs (including the destination bank) are unchanged. */
typedef struct { uint8_t slot[BANK_SLOTS][BANK_SLOT_BYTES]; } Bank;

bool bank_encode(const Bank *bank, uint8_t out[BANK_BYTES]);
bool bank_decode(Bank *dst, const uint8_t *input, size_t length);

/* Zero-based slots. Printable ASCII, 1..BANK_NAME_MAX, not all spaces.
   bank_name borrows until slot replacement or decode; NULL if absent/invalid. */
bool bank_put(Bank *bank, unsigned slot, const char *name, const Sound *sound);
bool bank_put_rack(Bank *bank,unsigned slot,const char *name,const Sound *sound,unsigned rack);
unsigned bank_rack(const Bank *bank,unsigned slot); /* RACK_COUNT if invalid or empty */
bool bank_get(const Bank *bank, unsigned slot, Sound *sound);
const char *bank_name(const Bank *bank, unsigned slot);

#endif
