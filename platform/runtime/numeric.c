#include "math.h"

/* Nearest integer reduction, Taylor on [-ln(2)/2,ln(2)/2]. Avoid forming
 * 2^128 or tiny scale factors before the final multiplication. */
float exp2f(float x)
{
    if (x!=x) return x;
    if (x>=128) return __builtin_inff();
    if (x<=-150) return 0;
    int n=(int)roundf(x);
    float r=(x-n)*0.69314718056f;
    float p=1+r*(1+r*(0.5f+r*(1.f/6+r*(1.f/24+r*(1.f/120+
            r*(1.f/720+r*(1.f/5040+r*(1.f/40320))))))));
    if (n==128) { p*=2; n--; }
    if (n < -126) { p*=0x1p-24f; n+=24; }
    return p*(AmBits){.u=(uint32_t)(n+127)<<23}.f;
}

float sqrtf(float x)
{
    if (x<0) return __builtin_nanf("");
    if (!isfinite(x) || x==0) return x;
    int tiny=x<FLT_MIN;
    if (tiny) x*=0x1p24f;
    /* Bisect the biased exponent, then refine by Newton iteration. */
    float y=(AmBits){.u=((AmBits){.f=x}.u>>1)+0x1fc00000u}.f;
    for (int k=0;k<4;k++) y=0.5f*(y+x/y);
    return tiny ? y*0x1p-12f : y;
}

float logf(float x)
{
    if (x<0) return __builtin_nanf("");
    if (x==0) return -__builtin_inff();
    if (!isfinite(x)) return x;
    int n=0;
    if (x<FLT_MIN) { x*=0x1p24f; n=-24; }
    AmBits m={.f=x};
    n+=(int)(m.u>>23)-127;
    m.u=(m.u&0x7fffffu)|0x3f800000u;
    if (m.f>1.41421356237f) { m.f*=0.5f; n++; }
    /* log(m)=2 atanh(z), |z| <= 0.172. */
    float z=(m.f-1)/(m.f+1), q=z*z;
    return n*0.69314718056f+2*z*(1+q*(1.f/3+q*(1.f/5+q*(1.f/7+q*(1.f/9+q/11)))));
}

/* Reduce to +/- pi/4 before polynomial evaluation. Split pi/2 so the
 * leading multiplication and subtraction are exact near each quadrant. */
static void circular(float x,float *s,float *c)
{
    if (!(fabsf(x)<=3.141593f)) { *s=*c=__builtin_nanf(""); return; }
    int n=(int)roundf(x*0.63661977237f);
    float r=(x-n*1.5707963705062866f)+n*4.37113882867e-8f, q=r*r;
    float a=r+r*q*(-1.f/6+q*(1.f/120+q*(-1.f/5040+q*(1.f/362880-q/39916800))));
    float b=1+q*(-0.5f+q*(1.f/24+q*(-1.f/720+q*(1.f/40320-q/3628800))));
    switch ((unsigned)n&3u) {
    case 0: *s=a; *c=b; break;
    case 1: *s=b; *c=-a; break;
    case 2: *s=-a; *c=-b; break;
    default: *s=-b; *c=a; break;
    }
}
float sinf(float x) { float s,c; circular(x,&s,&c); return s; }
float cosf(float x) { float s,c; circular(x,&s,&c); return c; }
float tanf(float x) { float s,c; circular(x,&s,&c); return s/c; }
