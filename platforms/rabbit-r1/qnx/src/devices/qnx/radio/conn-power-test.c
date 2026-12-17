#include "conn-power.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <libfdt.h>
static _Alignas(8) unsigned char tree[262144];
static struct model {
    unsigned ctrl,en,en1,writes,fail,delay,rails,revoked,stuck;
} hw;
static int reset(void *ctx) {return ctx==&hw && !hw.revoked;}
static int pool(void *ctx,uint64_t p,size_t n) {
    return ctx==&hw && ((p==0xbe000000 && n==3145728) || (p==0xbf000000 && n==4194304));
}
static uint64_t now(void *ctx) {assert(ctx==&hw);return hw.delay;}
static int wait_us(void *ctx,unsigned us) {assert(ctx==&hw);hw.delay+=us;return 0;}
static int rails(int on) {
    assert(hw.rails!=(unsigned)on && hw.ctrl==0x10012);
    hw.rails=on;return 0;
}
static int get(void *ctx,uint32_t reg,uint32_t *v) {
    assert(ctx==&hw);
    switch(reg) {
    case 0x1000632c:*v=hw.ctrl;break;
    case 0x10006180:*v=hw.ctrl&4?2:0;break;
    case 0x10006184:*v=!hw.stuck && (hw.ctrl&8)?2:0;break;
    case 0x10001220:case 0x10001228:*v=hw.en;break;
    case 0x10001250:*v=hw.en1;break;
    case 0x10001258:*v=hw.en1?0:0x40000;break;
    default:assert(0);return -1;
    }
    return 0;
}
static int put(void *ctx,uint32_t reg,uint32_t v) {
    static const unsigned trace[]={0x10016,0x1001e,0x1000e,0x1000c,0x1000d,
        0x14000,0x2000,0x40000,0x2000,0x40000,0x14000,
        0x1000f,0x1001f,0x1001e,0x1001a,0x10012};
    assert(ctx==&hw && hw.rails && hw.writes<16 && trace[hw.writes]==v);
    if(++hw.writes==hw.fail) return -1;
    switch(reg) {
    case 0x1000632c:hw.ctrl=v;break;
    case 0x100012a4:hw.en&=~v;break;
    case 0x100012ac:hw.en1&=~v;break;
    case 0x100012a0:hw.en|=v;break;
    case 0x100012a8:hw.en1|=v;break;
    default:assert(0);
    }
    return 0;
}
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t len=fread(tree,1,sizeof tree,f);fclose(f);
    struct soc1_domain d={.ctx=&hw,.held_in_reset=reset,.protected_pool=pool,
        .read32=get,.write32=put,.delay_us=wait_us};
    int node=fdt_path_offset(tree,"/consys@18002000"),bytes;
    const fdt32_t *clocks=fdt_getprop(tree,node,"clocks",&bytes);
    assert(clocks && bytes==8);
    fdt32_t saved[2],wrong[2];
    memcpy(saved,clocks,8);memcpy(wrong,clocks,8);wrong[1]=cpu_to_fdt32(2);
    assert(!fdt_setprop_inplace(tree,node,"clocks",wrong,8));
    struct soc1_power invalid={.domain=&d,.now=now,.rails=rails};
    hw=(struct model){.ctrl=0x10012,.en=0x16000,.en1=0x40000};
    assert(soc1_power_on(&invalid,tree,len,1000) && !hw.writes && !hw.rails);
    assert(!fdt_setprop_inplace(tree,node,"clocks",saved,8));
    for(unsigned fail=0;fail<=17;fail++) {
        hw=(struct model){.ctrl=0x10012,.en=0x16000,.en1=0x40000,.fail=fail,.stuck=fail==17};
        struct soc1_power p={.domain=&d,.now=now,.rails=rails};
        hw.revoked=1;
        assert(soc1_power_on(&p,tree,len,1000) && !hw.rails && !hw.writes);
        hw.revoked=0;
        assert(soc1_power_on(&p,tree,20,1000) && !hw.rails && !hw.writes);
        int rc=soc1_power_on(&p,tree,len,1000);
        if(!rc) {
            assert(p.state==SOC1_POWERED && hw.ctrl==0x1000d && !hw.en && !hw.en1);
            hw.revoked=1;
            assert(soc1_power_off(&p,1000) && hw.writes==8);
            hw.revoked=0;
            rc=soc1_power_off(&p,1000);
        }
        if(!fail) assert(!rc && p.state==SOC1_STOPPED && !hw.rails && hw.writes==16);
        else assert(rc && p.state==SOC1_TRANSITION && hw.rails &&
                    hw.writes==(fail==17?2:fail));
        assert(soc1_power_on(&p,tree,len,2000) && soc1_power_off(&p,2000));
    }
    puts("PASS MT6765 CONN power, both acknowledgements, ordered protection, 16 write failures and timeout");
}
