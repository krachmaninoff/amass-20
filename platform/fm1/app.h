#pragma once
#include "plat.h"

#define APP_NAME "AMASS-20"
#define APP_SPLASH
void app_splash(void);
#define APP_BLOCK 256u
#define APP_USB_ROUTE
#define APP_SYSEX
int app_sysex(const uint8_t *p,uint32_t n);
#define APP_TICK
#ifdef PLAT_HOST
#define APP_HOST_EXPECT
int app_expect(const char *what,int *got);
#endif
/* Preserve the FM-1 PAN5 map used by TALA. Calibration is read-only on NOR. */
#define AM_BANK_BASE 0xD8000u
enum { OBJ_PANEL, OBJ_BANK, OBJ_NOBJ };
#define APP_STORE_MAP { 0xDC000u, AM_BANK_BASE }
int am_store_authorized(uint32_t obj, uint32_t base, uint32_t previous);

void app_init(void);
void app_panic(void);
void app_tick(void);
void app_render(int32_t *lr,uint32_t frames,uint32_t master);
void app_ui_init(void);
void app_input_only(void);
void app_frame(void);
void app_say(const char *a,const char *b);
