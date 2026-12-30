#include "nvdata.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned fail,reads,corrupt;
static int read_sector(void *ctx,uint32_t lba,uint8_t *dst) {
    assert(lba>=4096 && lba<4096+32768);
    if(++reads==fail) return 0;
    assert(!fseek(ctx,(long)(lba-4096)*512,SEEK_SET));
    if(fread(dst,1,512,ctx)!=512) return 0;
    if(lba==4098 && corrupt) dst[corrupt]^=255;
    return 1;
}
int main(void) {
    const char *images[]={"../../../../nvtest/64bit.img","../../../../nvtest/^64bit.img"};
    for(int i=0;i<2;i++) {
        FILE *fp=fopen(images[i],"rb"); assert(fp);
        struct r1_media disk={fp,4096+32768,read_sector};
        struct r1_calibration c;
        reads=fail=corrupt=0;
        assert(!soc1_nvdata(&disk,4096,32768,&c));
        assert(c.bytes[2049]==75 && c.bytes[197] && c.bytes[240]);
        for(unsigned j=4;j<12;j++) assert(!c.bytes[j]);
        unsigned total=reads;
        uint8_t mac[6];
        reads=0;
        assert(!soc1_nvdata_bluetooth(&disk,4096,32768,mac));
        assert(!memcmp(mac,(uint8_t[]){2,0x11,0x22,0x33,0x44,0x55},6));
        for(unsigned n=reads,j=1;j<=n;j++) {
            reads=0;fail=j;mac[0]=9;
            assert(soc1_nvdata_bluetooth(&disk,4096,32768,mac) && !mac[0] && !mac[5]);
        }
        fail=0;
        for(fail=1;fail<=total;fail++) {
            reads=0; memset(&c,0xaa,sizeof c);
            assert(soc1_nvdata(&disk,4096,32768,&c));
            for(unsigned j=0;j<sizeof c.bytes;j++) assert(!c.bytes[j]);
        }
        fail=0;
        for(int j=0;j<3;j++) {
            corrupt=(unsigned[]){56,24,96}[j];
            assert(soc1_nvdata(&disk,4096,32768,&c));
        }
        assert(soc1_nvdata(&disk,4096,32769,&c));
        printf("PASS ext4 %s, %u read failures, bad magic, geometry, features and partition bounds\n",images[i],total);
        fclose(fp);
    }
}
