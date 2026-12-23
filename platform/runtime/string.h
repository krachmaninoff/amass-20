#pragma once
#include <stddef.h>
#include <stdint.h>

/* These three are supplied by felucca-bsp/chip/libc.c. */
void *memcpy(void *,const void *,unsigned);
void *memset(void *,int,unsigned);
int memcmp(const void *,const void *,unsigned);

static inline void *memmove(void *dst,const void *src,size_t n)
{
    unsigned char *d=dst;
    const unsigned char *s=src;
    if ((uintptr_t)d<(uintptr_t)s) {
        for (size_t i=0;i<n;i++) d[i]=s[i];
    } else {
        while (n) { n--; d[n]=s[n]; }
    }
    return dst;
}
