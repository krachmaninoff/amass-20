/* Private freestanding subset for src/, not a general libm. */
#pragma once
#include <stdint.h>
#include <float.h>
_Static_assert(sizeof(float)==4 && FLT_RADIX==2 && FLT_MANT_DIG==24, "requires binary32");
#ifdef __FAST_MATH__
#error Unsafe floating point options
#endif

typedef union { float f; uint32_t u; } AmBits;
#define isfinite(x) __builtin_isfinite(x)
static inline float fabsf(float x) { return __builtin_fabsf(x); }
static inline float copysignf(float x,float s) { return __builtin_copysignf(x,s); }
static inline float fminf(float x,float y) { return x<y || y!=y ? x : y; }
static inline float fmaxf(float x,float y) { return x>y || y!=y ? x : y; }
static inline float floorf(float x)
{
    if (!(fabsf(x)<0x1p23f) || x==0) return x;
    int i=(int)x;
    return (float)(i-(x<i));
}
static inline float roundf(float x)
{
    float a=fabsf(x);
    if (!(a<0x1p23f)) return x;
    int i=(int)a;
    return copysignf((float)(i+(a-i>=0.5f)),x);
}

float exp2f(float x);
float sqrtf(float x);
float logf(float x);
/* UI dial angles |x| <= pi; audio tan arguments |x| < pi/2. */
float sinf(float x);
float cosf(float x);
float tanf(float x);
