/* Only the controls.c readouts. Dispatch before default argument promotions
 * so a binary32 label needs neither varargs nor compiler-rt double conversions. */
#pragma once
#include <stddef.h>
int am_text(char *,size_t,const char *,const char *,const char *);
int am_decimal(char *,size_t,const char *,float,const char *);
#define AM_FMT4(d,n,f,x) _Generic((x),char *:am_text,const char *:am_text,default:am_decimal)(d,n,f,x,"")
#define AM_FMT5(d,n,f,x,u) am_decimal(d,n,f,x,u)
#define AM_SELECT(a,b,c,d,e,fn,...) fn
#define snprintf(...) AM_SELECT(__VA_ARGS__,AM_FMT5,AM_FMT4,unused)(__VA_ARGS__)
