#include "bank.h"
#include "controls.h"
#include <float.h>

_Static_assert(BANK_BYTES<=3840, "Bank exceeds payload budget");
_Static_assert(PARAMS==36 && KEY_CV==16 && JACK_COUNT==35, "Review v1 wire IDs");
_Static_assert(sizeof(float)==4 && FLT_RADIX==2 && FLT_MANT_DIG==24 &&
               FLT_MIN_EXP==-125 && FLT_MAX_EXP==128, "AM20 requires binary32");

enum { NAME_BYTES=BANK_NAME_MAX+1, ROUTES=5+4*PARAMS, RECORD_CRC=ROUTES+KEY_CV-1 };
_Static_assert(RECORD_CRC+4==BANK_RECORD_BYTES, "Review AM20 layout");
static const uint8_t bank_header[]={'A','M','B','K',1,BANK_SLOTS,BANK_BYTES&255,BANK_BYTES>>8};
static const uint8_t record_header[]={'A','M','2','0'};
_Static_assert(RACK_COUNT==16,"Review AM20 rack nibble");

/* Version 1 is always classic. Version 2 uses the high nibble for a
   nonzero rack; old readers reject it instead of playing the wrong synth. */
static unsigned record_rack(uint8_t version)
{
    if (version==1) return RACK_CLASSIC;
    return (version&15)==2 && version>=16 ? version>>4 : RACK_COUNT;
}

/* Reflected CRC-32 (zlib) for AM20. Use Castagnoli for the envelope:
   a valid record with its CRC has a constant residue under its own CRC. */
#define RECORD_POLY UINT32_C(0xedb88320)
#define BANK_POLY   UINT32_C(0x82f63b78)
static uint32_t bank_crc(const uint8_t *p, size_t count, uint32_t poly)
{
    uint32_t crc=UINT32_MAX;
    for (size_t i=0;i<count;++i) {
        crc^=p[i];
        for (int bit=0;bit<8;++bit) crc=(crc>>1)^((crc&1)?poly:0);
    }
    return ~crc;
}

static uint32_t read_le32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void write_le32(uint8_t *p, uint32_t value)
{
    for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(value>>(8*i));
}

/* The v1 float has the same bit order as uint32_t on supported hosts.
   Never interpret an unaligned wire address as a float. */
typedef union { float value; uint32_t bits; } BankFloat;

static bool read_record(const uint8_t *p, Sound *out)
{
    for (size_t i=0;i<sizeof record_header;++i)
        if (p[i]!=record_header[i]) return false;
    if (record_rack(p[4])>=RACK_COUNT) return false;
    if (read_le32(p+RECORD_CRC)!=bank_crc(p,RECORD_CRC,RECORD_POLY)) return false;

    Sound temp={0};
    for (int id=0;id<PARAMS;++id) {
        BankFloat x={.bits=read_le32(p+5+4*id)};
        if ((x.bits&0x7f800000u)==0x7f800000u || !control_set(&temp,id,x.value))
            return false;
    }
    for (int j=1;j<KEY_CV;++j) temp.cables.from[j]=p[ROUTES+j-1];
    if (!patch_valid(&temp.cables)) return false;
    if (out) *out=temp;
    return true;
}

static bool valid_name(const uint8_t *p)
{
    bool visible=false;
    for (unsigned i=0;i<NAME_BYTES;++i) {
        if (!p[i]) {
            for (++i;i<NAME_BYTES;++i) if (p[i]) return false;
            return visible;
        }
        if (p[i]<32 || p[i]>126) return false;
        if (p[i]!=' ') visible=true;
    }
    return false;
}

static bool valid_slot(const uint8_t *p)
{
    if (p[0]) return valid_name(p) && read_record(p+NAME_BYTES,NULL);
    for (unsigned i=1;i<BANK_SLOT_BYTES;++i) if (p[i]) return false;
    return true;
}

bool bank_put(Bank *bank, unsigned slot, const char *name, const Sound *sound)
{
    return bank_put_rack(bank,slot,name,sound,RACK_CLASSIC);
}

bool bank_put_rack(Bank *bank,unsigned slot,const char *name,const Sound *sound,unsigned rack)
{
    if (!bank || slot>=BANK_SLOTS || rack>=RACK_COUNT || !name || !sound || !patch_valid(&sound->cables))
        return false;
    uint8_t next[BANK_SLOT_BYTES]={0};
    for (unsigned i=0;i<NAME_BYTES && name[i];++i) next[i]=(uint8_t)name[i];
    if (!valid_name(next)) return false;

    uint8_t *p=next+NAME_BYTES;
    for (size_t i=0;i<sizeof record_header;++i) p[i]=record_header[i];
    p[4]=rack?(uint8_t)((rack<<4)|2):1;
    for (int id=0;id<PARAMS;++id) {
        BankFloat x={.value=control_get(sound,id)};
        write_le32(p+5+4*id,x.bits);
    }
    for (int j=1;j<KEY_CV;++j) p[ROUTES+j-1]=sound->cables.from[j];
    write_le32(p+RECORD_CRC,bank_crc(p,RECORD_CRC,RECORD_POLY));
    if (!read_record(p,NULL)) return false;
    for (unsigned i=0;i<BANK_SLOT_BYTES;++i) bank->slot[slot][i]=next[i];
    return true;
}

const char *bank_name(const Bank *bank, unsigned slot)
{
    if (!bank || slot>=BANK_SLOTS || !valid_name(bank->slot[slot])) return NULL;
    return (const char *)bank->slot[slot];
}

unsigned bank_rack(const Bank *bank,unsigned slot)
{
    return bank_name(bank,slot)?record_rack(bank->slot[slot][NAME_BYTES+4]):RACK_COUNT;
}

bool bank_get(const Bank *bank, unsigned slot, Sound *sound)
{
    return sound && bank_name(bank,slot) && read_record(bank->slot[slot]+NAME_BYTES,sound);
}

bool bank_encode(const Bank *bank, uint8_t out[BANK_BYTES])
{
    if (!bank || !out) return false;
    for (unsigned s=0;s<BANK_SLOTS;++s) if (!valid_slot(bank->slot[s])) return false;

    size_t pos=0;
    for (;pos<sizeof bank_header;++pos) out[pos]=bank_header[pos];
    for (unsigned s=0;s<BANK_SLOTS;++s)
        for (unsigned i=0;i<BANK_SLOT_BYTES;++i) out[pos++]=bank->slot[s][i];
    write_le32(out+pos,bank_crc(out,pos,BANK_POLY));
    return true;
}

bool bank_decode(Bank *dst, const uint8_t *input, size_t length)
{
    if (!dst || !input || length!=BANK_BYTES) return false;
    for (size_t i=0;i<sizeof bank_header;++i) if (input[i]!=bank_header[i]) return false;
    if (read_le32(input+length-4)!=bank_crc(input,length-4,BANK_POLY)) return false;

    /* Validate one Sound at a time against the immutable payload. Only the
       second, infallible pass touches dst; no bank-sized stack temporary. */
    size_t pos=sizeof bank_header;
    for (unsigned s=0;s<BANK_SLOTS;++s)
        if (!valid_slot(input+pos+s*BANK_SLOT_BYTES)) return false;
    for (unsigned s=0;s<BANK_SLOTS;++s)
        for (unsigned i=0;i<BANK_SLOT_BYTES;++i) dst->slot[s][i]=input[pos++];
    return true;
}
