#include "capability.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static _Alignas(16) uint8_t pool[0x300000];
static uint32_t regs[1024];
static unsigned tx,rx,ticks,fault;
static int owned(void *ctx) {return ctx==regs;}
static void frame(uint8_t *b,uint8_t seq) {
    memset(b,0,128);
    b[0]=128; b[3]=224; b[16]=112; b[19]=224; b[20]=0xec; b[21]=seq; b[28]=4;
    unsigned sizes[]={20,24,8,12};
    for(unsigned i=0,pos=32;i<4;i++) {
        b[pos]=5+i; b[pos+4]=sizes[i]; pos+=8;
        if(i==0) {b[pos]=0x65;b[pos+1]=0x67;}
        if(i==1) {b[pos]=1;b[pos+2]=42;}
        if(i==2) {b[pos]=2;b[pos+5]=9;}
        if(i==3) {b[pos]=b[pos+1]=b[pos+2]=b[pos+4]=1;b[pos+3]=2;}
        pos+=sizes[i];
    }
}
static void reply(uint8_t seq) {
    uint32_t *r=(uint32_t *)(pool+4096+rx*16);
    assert(r[1]==2304u<<16);
    uint8_t *b=pool+(r[0]-0xbe000000u);
    frame(b,seq);
    if(fault==2) b[39]=255;
    r[1]=fault==3?0xc9010000u:0xc0800000u;
    rx=(rx+1)%16;
}
static uint64_t step(void *ctx) {
    assert(ctx==regs);
    if(regs[0x3f8/4]!=tx) {
        uint32_t *d=(uint32_t *)(pool+(regs[0x3f0/4]-0xbe000000u)+tx*16);
        uint8_t *b=pool+(d[0]-0xbe000000u);
        assert(d[1]==0x40400000 && b[0]==64 && b[3]==128 && b[5]==160 &&
               b[7]==2 && b[32]==32 && b[36]==138 && b[37]==160 &&
               !b[38] && b[42]==3 && regs[0x338/4]==0);
        reply(b[39]-1);
        if(fault!=1) reply(b[39]);
        d[1]|=0x80000000u;
        tx=(tx+1)%256;
    }
    return ++ticks;
}
int main(void) {
    struct soc1_caps caps={0};
    uint8_t b[128];
    frame(b,99);
    for(unsigned n=0;n<128;n++) assert(soc1_parse_caps(b,n,99,&caps)<0);
    assert(soc1_parse_caps(b,128,98,&caps)<0);
    for(unsigned i=0;i<128;i++) {
        uint8_t old=b[i]; b[i]=255;
        (void)soc1_parse_caps(b,128,99,&caps); b[i]=old;
    }
    for(fault=0;fault<5;fault++) {
        memset(regs,0,sizeof regs);
        ticks=tx=rx=0;
        struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
            .pdma=regs,.register_bytes=4096,.context=regs,.now=step,.owned=owned};
        struct soc1_hif h;
        struct soc1_startup s={.bus=&a,.hif=&h,.attempted=1};
        assert(!soc1_axi_prepare(&a,&h));
        regs[0x3fc/4]=1;
        assert(soc1_axi_bind(&a)<0 && !regs[0x330/4]);
        regs[0x3fc/4]=0;
        assert(!soc1_axi_bind(&a));
        regs[0x208/4]=5;
        assert(soc1_query_caps(&s,&caps,100)<0 && !tx);
        s.ready=1;
        if(fault==4) regs[0x3f0/4]++;
        if(fault) {
            memset(&caps,0,sizeof caps);
            assert(soc1_query_caps(&s,&caps,100)<0 && a.poisoned && !caps.chip);
        } else {
            for(unsigned i=0;i<300;i++) {
                assert(!soc1_query_caps(&s,&caps,10000));
                assert(caps.chip==0x6765 && caps.build==42 && caps.mac[5]==9 &&
                       caps.band5 && caps.streams==1 && caps.bw==2);
            }
            assert(tx==44 && h.sequence==44 && rx==8);
        }
    }
    puts("PASS TX15, 300 capability queries, RX1 sequence filtering, queue wrap, truncated and corrupt events, stale reply, ring ownership");
}
