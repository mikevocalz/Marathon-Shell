#include "firmware-set.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    const char *names[]={"soc1_0_ram_mcu_1_1_hdr.bin","soc1_0_ram_bt_1_1_hdr.bin",
        "soc1_0_ram_wifi_1_1_hdr.bin","soc1_0_patch_mcu_1_1_hdr.bin","WIFI_RAM_CODE_soc1_0_1_1.bin"};
    struct firmware_blob files[5];
    uint8_t *buf[5],*ram=malloc(0x400000),factory[2050]={1,8,[4]=22,[10]=33,[2049]=75};
    assert(ram);memset(ram,0xad,0x400000);
    for(int i=0;i<5;i++) {
        FILE *f=fopen(names[i],"rb");assert(f && !fseek(f,0,SEEK_END));
        long n=ftell(f);rewind(f);assert(n>0);buf[i]=malloc(n);
        assert(buf[i] && fread(buf[i],1,n,f)==(size_t)n);fclose(f);
        files[i]=(struct firmware_blob){buf[i],n};
    }
    struct soc1_image img={0};
    for(int i=0;i<5;i++){
        buf[i][99]^=1;
        assert(soc1_stage_verified(&img,files,factory,sizeof factory,ram,0x400000)<0);
        assert(!img.classic.bytes && ram[0]==0xad && ram[0x177000]==0xad);
        buf[i][99]^=1;
    }
    assert(soc1_stage_verified(&img,files,factory,2049,ram,0x400000)<0);
    assert(soc1_stage_verified(&img,files,factory,sizeof factory,buf[1],0x400000)<0);
    assert(!soc1_stage_verified(&img,files,factory,sizeof factory,ram,0x400000));
    assert(img.classic.bytes==buf[3] && img.n9[0].source==buf[4]);
    assert(!img.calibration.bytes[4] && !img.calibration.bytes[10] && img.calibration.bytes[2049]==75);
    assert(!memcmp(ram,buf[0]+48,files[0].size-48) &&
           !memcmp(ram+0x177000,buf[4]+0xf50+0x150+0x2590,0x75470));
    for(int i=0;i<5;i++) free(buf[i]);
    free(ram);
    puts("PASS all five vendor digests, corrupted payloads, sanitized calibration and WMT/N9 staging");
}
