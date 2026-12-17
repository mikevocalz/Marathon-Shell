#include "stage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    const char *files[]={"soc1_0_ram_mcu_1_1_hdr.bin","soc1_0_ram_bt_1_1_hdr.bin",
        "soc1_0_ram_wifi_1_1_hdr.bin","soc1_0_patch_mcu_1_1_hdr.bin"};
    struct firmware_blob inputs[4];
    uint8_t *raw[4], *memory=malloc(0x400000);
    assert(memory);
    struct r1_patch records[4];
    for (int i=0; i<4; ++i) {
        FILE *f=fopen(files[i],"rb");
        assert(f && !fseek(f,0,SEEK_END));
        long n=ftell(f); rewind(f); assert(n>48);
        raw[i]=malloc(n);
        assert(raw[i] && fread(raw[i],1,n,f)==(size_t)n);
        fclose(f);
        inputs[i]=(struct firmware_blob){raw[i],(size_t)n};
    }
    memset(memory,0xaa,0x400000);
    assert(prepare_soc1(inputs,memory,0x3fffff,records));
    for(int i=0;i<4;++i) {
        raw[i][25]^=1;
        assert(prepare_soc1(inputs,memory,0x400000,records));
        raw[i][25]^=1;
        assert(memory[0]==0xaa && memory[0x140000]==0xaa);
    }
    assert(!prepare_soc1(inputs,memory,0x400000,records));
    unsigned where[]={0,0x80000,0x140000};
    for(int i=0;i<3;++i) {
        assert(!memcmp(memory+where[i],raw[i]+48,inputs[i].size-48));
        assert(!memory[where[i]+inputs[i].size-48]);
    }
    for(int i=0;i<4;++i)free(raw[i]);
    free(memory);
    puts("PASS SOC1 E1 MCU, BT and Wi-Fi payloads, gaps, atomic refusal and separate classic patch");
}
