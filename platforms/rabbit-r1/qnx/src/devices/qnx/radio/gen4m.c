#include "gen4m.h"
#include <string.h>
#include <zlib.h>

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

int gen4m_prepare(struct firmware_blob f, uint8_t *ram, size_t size, struct gen4m_region host[3]) {
    /* Rabbit gen4m chips/common/fw_dl.c and include/chips/fw_dl.h.
     * This board has three encrypted download regions and two EMI regions. */
    static const uint32_t target[]={0x57000,0x2010000,0x40100200,0xf0177000,0xf01fe000};
    static const uint32_t lengths[]={0xf50,0x150,0x2590,0x75470,0x236d0};
    if (!f.bytes || f.size!=639704 || !host || !ram || size!=0x400000) return -1;
    const uint8_t *common=f.bytes+f.size-36;
    if (memcmp(common,(uint8_t[]){7,0,5,2,1,0,0},7) ||
        le32(common+32)!=0x356f2c47 || crc32(0,f.bytes,(uInt)f.size-4)!=le32(common+32)) return -1;
    struct gen4m_region parts[5];
    size_t offset=0;
    for (unsigned i=0;i<5;++i) {
        const uint8_t *r=common-200+i*40;
        uint32_t addr=le32(r+16), len=le32(r+20);
        if (addr!=target[i] || len!=lengths[i] || r[24]!=(i<3?7:128) ||
            len>f.size-236-offset || le32(r+4) || le32(r+8)) return -1;
        parts[i]=(struct gen4m_region){addr,len,i<3?0x8000000fu:0,f.bytes+offset};
        offset+=len;
    }
    if (offset!=f.size-360 || memcmp(f.bytes+offset,"################",16)) return -1;
    for (unsigned i=3;i<5;++i) {
        size_t at=parts[i].address&0xffffffu;
        if (at>size || parts[i].length>size-at) return -1;
    }
    for (unsigned i=3;i<5;++i)
        memcpy(ram+(parts[i].address&0xffffffu),parts[i].source,parts[i].length);
    memcpy(host,parts,3*sizeof(*host));
    return 0;
}
