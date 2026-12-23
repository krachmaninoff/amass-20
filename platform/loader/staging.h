/* AMASS-20: called before any boot cleanup or new OTA session. M-Flasher
   installs the app directly, so old bytes are not evidence of OTA ownership.
   Allow only blank NOR or the pinned JLFS staging layout. */
static int am_erased_range(uint32_t off, uint32_t length)
{
    uint8_t bytes[128];
    while (length) {
        uint32_t n=length>sizeof bytes ? sizeof bytes : length;
        if (ota_fread(off,bytes,n)) return 0;
        for (uint32_t i=0;i<n;++i) if (bytes[i]!=0xff) return 0;
        off+=n;
        length-=n;
    }
    return 1;
}

static int am_staging_owned(void)
{
    static const uint8_t name[16]="LOADER.BIN";
    uint8_t h[64],r[112];
    if (ota_fread(OTA_AREA,h,sizeof h)) return 0;
    if (ota_rd32(h)==0xffffffffu) return am_erased_range(OTA_AREA,OTA_AREA_LEN);
    uint32_t length=ota_rd32(h+8);
    if (length<64 || length>OTA_AREA_LEN-0x1e0u ||
        ota_crc16(h+2,30,0)!=ota_rd16(h) || ota_rd16(h+2)!=0xffffu ||
        ota_rd32(h+4)!=OTA_AREA || ota_rd32(h+12)!=0xffffff41u ||
        !ota_memeq(h+16,name,16) || ota_crc16(h+34,30,0)!=ota_rd16(h+32) ||
        ota_rd32(h+40)!=0x01c0a800u) return 0;
    /* A completed loader erases its record sector. An intact record is
       acceptable only with a valid CRC, matching layout and staging pointer. */
    if (!am_erased_range(OTA_AREA+length,OTA_RES-OTA_AREA-length)) return 0;
    if (am_erased_range(OTA_RES,256)) return 1;
    if (ota_fread(OTA_RES,r,sizeof r)) return 0;
    return ota_rd16(r+2)==0x5a0du && ota_rd16(r+6)==0x5441u &&
           ota_rd32(r+72)==OTA_AREA && ota_crc16(r+2,78,0)==ota_rd16(r) &&
           am_erased_range(OTA_RES+sizeof r,256-sizeof r);
}
