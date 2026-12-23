#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../platform/fm1/app.h"
#include "panel.inc"
#define FELUCCA_ID "FM-1_43000"
#include "bsp/chip/ota.c"
static uint8_t area[OTA_AREA_LEN];
static unsigned erases;
static int bad_read,stored_len;
static panel_t stored;
int plat_store_size(uint32_t obj) { assert(obj==0); return stored_len; }
int plat_store_load(uint32_t obj,void *dst,uint32_t n) {
    assert(obj==0 && n==sizeof stored); memcpy(dst,&stored,n); return (int)n;
}
static int ota_fread(uint32_t off,void *p,uint32_t n) {
    assert(off>=OTA_AREA && off+n<=OTA_AREA+sizeof area);
    if (bad_read) return -1;
    memcpy(p,area+off-OTA_AREA,n); return 0;
}
static int ota_prog(uint32_t off,const void *p,uint32_t n) {
    assert(off>=OTA_AREA && off+n<=OTA_AREA+sizeof area);
    memcpy(area+off-OTA_AREA,p,n); return 0;
}
static int ota_erase(uint32_t off) {
    assert(off>=OTA_AREA && off<OTA_AREA+sizeof area && !(off&4095));
    memset(area+off-OTA_AREA,255,4096); ++erases; return 0;
}
static int ota_wire_send(const uint8_t *p,uint32_t n) { (void)p;(void)n;assert(0);return -1; }
static int ota_frame_get(const uint8_t **p,uint32_t *n) { (void)p;(void)n;assert(0);return 0; }
static void ota_frame_done(void) { assert(0); }
static uint32_t ota_now_ms(void) { assert(0); return 0; }
static void ota_idle(void) { assert(0); }
static void ota_show(uint32_t step,int32_t code) { assert(step==9 && code==-51); }
static void ota_commit(const uint8_t *p) { (void)p;assert(0); }

int main(void) {
    stored=PANEL_DEFAULT; stored.dir[0]=-1; stored_len=sizeof stored;
    panel_init(); assert(panel.dir[0]==-1);
    stored.enc[0]=stored.enc[1]; panel_init(); assert(panel.dir[0]==1);
    stored=PANEL_DEFAULT; stored.dir[0]=-1; ++stored_len;
    panel_init(); assert(panel.dir[0]==1);
    memset(area,255,sizeof area);
    assert(am_staging_owned() && ota_boot_cleanup()==0 && !erases);
    for (unsigned i=0;i<sizeof area;i+=251) {
        area[i]=0; assert(ota_boot_cleanup()<=0 && ota_session()==-51 && !erases); area[i]=255;
    }
    assert(ota_stage_head(512)==0);
    ota_wr32(area+40,0x01c0a800u); ota_wr16(area+32,ota_crc16(area+34,30,0));
    bad_read=1; assert(ota_boot_cleanup()<0 && !erases); bad_read=0;
    area[701]=1; assert(ota_boot_cleanup()<0 && !erases); area[701]=255;
    ota_record(area+OTA_RES-OTA_AREA,112);
    assert(ota_boot_cleanup()==1 && erases==5);
    assert(ota_boot_cleanup()==0 && erases==5);
    puts("PASS: read-only calibration, blank, foreign, failed read, completed and repeated boot cleanup");
}
