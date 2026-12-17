#include "startup.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static _Alignas(16) uint8_t pool[0x300000], firmware[639704],ram[0x400000];
static uint32_t wifi[0x100000/4];
#define regs (wifi+0x4000/4)
static unsigned ticks,tx,rx,mode;
static int owned(void *ctx) {return ctx==regs && !(mode==3 && ticks>3);}
static uint64_t step(void *ctx) {
    assert(ctx==regs);
    if (regs[0x338/4]!=tx && mode!=1) {
        uint32_t *d=(uint32_t *)(pool+tx*16);
        uint8_t *b=pool+(d[0]-0xbe000000u);
        assert((d[1]>>30)==1 && (d[1]>>16&16383)==(unsigned)b[0]+256u*b[1]);
        if (b[36]==2) {
            wifi[0xc1140/4]=mode==8?2:mode==9?UINT32_MAX:6;
            assert(b[0]==72 && b[64]==2 && !memcmp(b+65,(uint8_t[7]){0},7));
        }
        if (b[36]) {
            uint32_t *r=(uint32_t *)(pool+4096+rx*16);
            assert(r[1]==2304u<<16);
            uint8_t *event=pool+(r[0]-0xbe000000u)+16;
            memcpy(event,(uint8_t[]){12,0,0,224,1,b[39],0,0,0,1,0,0},12);
            r[1]=0xc01c0000u;
            if(mode==2) r[1]^=0x40000000u;
            if(mode==4) r[0]++;
            if(mode==5) event[5]++;
            rx=(rx+1)%16;
        }
        d[1]|=0x80000000u; tx=(tx+1)%256;
    }
    return ++ticks;
}
int main(void) {
    struct gen4m_region parts[3];
    FILE *fp=fopen("firmware/WIFI_RAM_CODE_soc1_0_1_1.bin","rb");
    assert(fp && fread(firmware,1,sizeof firmware,fp)==sizeof firmware); fclose(fp);
    assert(!gen4m_prepare((struct firmware_blob){firmware,sizeof firmware},ram,sizeof ram,parts));
    for (mode=0;mode<11;mode++) {
        ticks=tx=rx=0;
        memset(wifi,0,sizeof wifi);
        struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
            .pdma=regs,.register_bytes=4096,.context=regs,.now=step,.owned=owned};
        struct soc1_hif h;
        regs[0x208/4]=1;
        assert(soc1_axi_prepare(&a,&h)<0);
        regs[0x208/4]=0;
        assert(!soc1_axi_prepare(&a,&h));
        regs[0x584/4]=1;
        assert(soc1_axi_bind(&a)<0 && !regs[0x330/4]);
        regs[0x584/4]=0;
        regs[0x41c/4]=1;
        assert(soc1_axi_bind(&a)<0 && !regs[0x330/4]);
        regs[0x41c/4]=0;
        assert(!soc1_axi_bind(&a) && soc1_axi_bind(&a)<0);
        regs[0x208/4]=5;
        if(mode==6) regs[0x330/4]++;
        if(mode>=7) {
            struct soc1_startup s={.bus=&a,.hif=&h,.wifi=wifi,.bytes=sizeof wifi};
            if(mode==10) wifi[0xc1140/4]=6;
            assert(soc1_boot_n9(&s,parts,1,500)==(mode==7?0:-1));
            assert(s.ready==(mode==7) && a.poisoned==(mode!=7));
            assert(soc1_boot_n9(&s,parts,1,500)<0);
            if(mode==10) assert(!tx);
        } else if(!mode) {
            for(unsigned i=0;i<25;i++) assert(!soc1_download(&h,parts,10000));
            assert(a.tx==19 && a.rx==10 && !a.poisoned);
            assert(soc1_start_n9(&h,2,10000)<0);
            assert(!soc1_start_n9(&h,1,10000) && a.tx==20 && a.rx==11);
        } else assert(soc1_download(&h,parts,100)<0);
    }
    puts("PASS N9 ready, stale, partial and failed reads, reset ring binding, 276 TX and 76 RX descriptors including N9 start, wrap, stuck DMA, segmented event, ownership, changed pointer, sequence and ring base");
}
