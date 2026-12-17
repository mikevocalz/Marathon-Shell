#include "afe.h"

/* Rabbit 8167c8c, mt6765-sound.c and mtk-soc-afe-connection.c.
 * Exclusive PCM16 at 48 kHz. No IRQ or shared clock changes here. */
enum { DAC=0x10, FORMAT=0x14, I2S=0x34, WIDTH=0x6c, MSB=0xcc,
       DL=0x108, UL=0x114, ADDA=0x124, MON=0x2ec, HD=0x3f8, ALIGN=0x3fc };
static int io(struct r1_afe *a,unsigned r,uint32_t *v,int write){
    struct sound *s=a->io;
    return !s || !s->owned || !s->afe || s->owned(s->ctx)!=1 ||
           s->afe(s->ctx,r,v,write) || s->owned(s->ctx)!=1;
}
static int expect(struct r1_afe *a,unsigned reg,uint32_t mask,uint32_t want){
    uint32_t v=0;
    return io(a,reg,&v,0) || (v&mask)!=want;
}
static int change(struct r1_afe *a,unsigned r,uint32_t mask,uint32_t value){
    uint32_t v=0;
    if(a->count>=sizeof a->changes/sizeof *a->changes || (value&~mask) ||
       io(a,r,&v,0)) return -1;
    unsigned i=a->count++;
    a->changes[i].reg=r;
    a->changes[i].mask=mask;
    a->changes[i].old=v&mask;
    v=(v&~mask)|value;
    return io(a,r,&v,1) || expect(a,r,mask,value);
}
int r1_afe_stop(struct r1_afe *a){
    if(!a || !a->io || !a->delay_us || a->quarantined) return -1;
    while(a->count){
        unsigned i=a->count-1,r=a->changes[i].reg;
        uint32_t v=0,mask=a->changes[i].mask;
        if(r==DAC && mask==1 && a->delay_us(a->io->ctx,125)) goto lost;
        if(io(a,r,&v,0)) goto lost;
        v=(v&~mask)|a->changes[i].old;
        if(io(a,r,&v,1) || expect(a,r,mask,a->changes[i].old)) goto lost;
        if(r==DAC && mask==1){
            for(unsigned n=0;;++n){
                if(io(a,MON,&v,0)) goto lost;
                if(!(v&1)) break;
                if(n==99 || a->delay_us(a->io->ctx,10)) goto lost;
            }
        }
        --a->count;
    }
    a->running=0;
    return 0;
lost:
    a->quarantined=1;
    return -1;
}
#define SET(reg,mask,value) do { if(change(a,reg,mask,value)) goto abort_start; } while(0)
#define FULL(reg,value) SET(reg,UINT32_MAX,value)
int r1_afe_start(struct r1_afe *a,const struct r1_stream *s){
    if(!a || a->running || a->quarantined || a->count || !a->delay_us ||
       !s || !s->mapped || s->ring.rate!=48000 || s->ring.last) return -1;
    const struct pcm *p=&s->ring;
    unsigned cap=p->capture,lo=cap?0x80:0x40,hi=cap?0xb30:0xb00;
    if(cap>1 || p->frame!=(cap?4u:2u) || !p->base || (p->base&63) ||
       p->bytes<1024 || p->bytes>262144 || (p->bytes&63) ||
       p->base>UINT32_MAX-(p->bytes-1) ||
       expect(a,DAC,UINT32_MAX,0) || expect(a,MON,1,0) ||
       expect(a,ADDA,1,0) || expect(a,UL,1,0) || expect(a,DL,1,0) ||
       expect(a,I2S,1,0) || expect(a,hi,UINT32_MAX,0) ||
       expect(a,hi+8,UINT32_MAX,0) || expect(a,lo,UINT32_MAX,p->base) ||
       expect(a,lo+8,UINT32_MAX,p->base+p->bytes-1)) return -1;
    SET(MSB,1u<<28,0);
    SET(ALIGN,cap?32u:1u,0);
    SET(HD,cap?3u<<10:3u,0);
    if(cap){
        SET(WIDTH,3u<<9,0);
        SET(FORMAT,(15u<<16)|(1u<<27),10u<<16);
        FULL(0xe40,0x31);
        FULL(0xe00,0);
        SET(0x120,1,0);
        FULL(0x290,0);
        FULL(0x294,0x3fb8);
        FULL(0x298,0x3fb80000);
        FULL(0x29c,0x3fb80000);
        FULL(0x2a0,0xc048);
        FULL(UL,(3u<<17)|(1u<<10));
        SET(0xe20,1,0);
        FULL(0x924,0);
        FULL(0x928,0);
        FULL(0x440,1u<<3);
        FULL(0x444,1u<<4);
    } else {
        SET(WIDTH,(3u<<3)|(3u<<28),0);
        SET(FORMAT,15u|(1u<<21),10u|(1u<<21));
        FULL(0x260,0);
        FULL(0x264,0);
        FULL(DL,0x83001802);
        FULL(0x10c,0xf74f0000);
        SET(0xc50,63,0x1d);
        FULL(I2S,0xa0a);
        FULL(0x90c,0);
        FULL(0x910,0);
        FULL(0x970,0);
        FULL(0x974,0);
        FULL(0x2c,1u<<5);
        FULL(0x30,1u<<6);
        FULL(0x4bc,1u<<5);
        FULL(0x4c0,1u<<6);
    }
    SET(DAC,1,1);
    SET(ADDA,1,1);
    SET(cap?UL:DL,1,1);
    if(!cap) SET(I2S,1,1);
    SET(DAC,cap?8u:2u,cap?8u:2u);
    a->running=1;
    return 0;
abort_start:
    (void)r1_afe_stop(a);
    return -1;
}
