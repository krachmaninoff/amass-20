#include "stdio.h"
#include "math.h"

static int equal(const char *a,const char *b)
{
    while (*a && *a==*b) { a++; b++; }
    return *a==*b;
}

static int emit(char *d,size_t cap,const char *a,const char *b)
{
    size_t n=0;
    for (int part=0;part<2;part++) {
        for (const char *p=part ? b : a;*p;p++,n++) if (n+1<cap) d[n]=*p;
    }
    if (cap) d[n<cap ? n : cap-1]=0;
    return (int)n;
}

int am_text(char *d,size_t cap,const char *fmt,const char *text,const char *unused)
{
    (void)unused;
    return emit(d,cap,equal(fmt,"%s") ? text : "?","");
}

int am_decimal(char *d,size_t cap,const char *fmt,float x,const char *unit)
{
    unsigned places;
    if (equal(fmt,"%.1f%%")) { places=1; unit="%"; }
    else if (equal(fmt,"%.0f MS")) { places=0; unit="MS"; }
    else if (equal(fmt,"%.0f %s")) places=0;
    else if (equal(fmt,"%.2f %s")) places=2;
    else return emit(d,cap,"?","");
    if (!(fabsf(x)<=20000)) return emit(d,cap,"?","");

    /* Exact scaled significand fits uint32_t. Round once, ties to even. */
    uint32_t bits=(AmBits){.f=x}.u;
    unsigned shift=150-((bits>>23)&255u);
    uint32_t m=((bits&0x7fffffu)|0x800000u)*(places==2 ? 100u : places ? 10u : 1u);
    unsigned value=0;
    if (shift<32) {
        value=m>>shift;
        unsigned rem=m-(value<<shift), half=1u<<(shift-1);
        if (rem>half || (rem==half && (value&1))) value++;
    }
    char tmp[16], *p=tmp+sizeof tmp;
    *--p=0;
    if (*unit!='%') *--p=' ';
    for (unsigned i=0;i<places;i++) { *--p='0'+value%10; value/=10; }
    if (places) *--p='.';
    do { *--p='0'+value%10; value/=10; } while (value);
    if (bits>>31) *--p='-';
    return emit(d,cap,p,unit);
}
