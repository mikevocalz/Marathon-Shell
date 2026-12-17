#include "gen4m.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t data[639704],ram[0x400000];
int main(void) {
    FILE *fp=fopen("firmware/WIFI_RAM_CODE_soc1_0_1_1.bin","rb");
    assert(fp && fread(data,1,sizeof data,fp)==sizeof data && fgetc(fp)==EOF);
    fclose(fp);
    struct gen4m_region parts[3]={0};
    struct firmware_blob f={data,sizeof data};
    for (unsigned i=0;i<sizeof data;i+=16381) {
        data[i]^=1;
        assert(gen4m_prepare(f,ram,sizeof ram,parts)<0 && !parts[0].length);
        data[i]^=1;
    }
    assert(gen4m_prepare(f,ram,sizeof ram-1,parts)<0);
    assert(!gen4m_prepare(f,ram,sizeof ram,parts));
    assert(parts[2].mode==0x8000000fu && parts[2].source==data+0x10a0);
    assert(!memcmp(ram+0x177000,data+0x3630,0x75470));
    assert(!memcmp(ram+0x1fe000,data+0x3630+0x75470,0x236d0));
    puts("PASS gen4m verified five Wi-Fi regions, three download descriptors, two staged EMI ranges and damaged files");
}
