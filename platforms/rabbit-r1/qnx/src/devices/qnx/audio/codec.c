#include "codec.h"
#include <stddef.h>
/* MT6357 standalone playback only. Board lease covers PMIC, audio GPIO,
 * 26MHz source, regulator, NCP clock and excludes concurrent ADC owners.
 * Address zero denotes a delay in microseconds. */
struct op {uint16_t addr,value,mask;};
#define DEC(n) (0x2208+2*(n))
#define NCP(n) (0x20b4+2*(n))
#define FULL(reg,val) {reg,val,65535}
#define WAIT(us) {0,us,0}
static const struct op start[]={
    {DEC(6),0x280,0xfff},FULL(DEC(7),0xa8),FULL(DEC(7),0x28),
    {DEC(2),0x400,0x400},WAIT(250),{0x2112,0,0xc4},WAIT(250),
    FULL(0x211a,6),FULL(0x2116,0xcba1),FULL(0x211a,3),FULL(0x211a,11),
    {0x2108,1,1},FULL(0x210a,1),FULL(0x2110,0),
    FULL(DEC(0),0x3000),FULL(DEC(3),16),FULL(DEC(4),16),
    {DEC(2),512,512},FULL(0x228a,0xf9f),
    FULL(NCP(1),1),FULL(NCP(2),44),FULL(NCP(0),1),FULL(NCP(4),2),FULL(NCP(3),0),
    WAIT(250),{DEC(12),0x1055,0x1055},FULL(DEC(13),1),WAIT(100),
    {DEC(8),0,7},{0x2288,0x10b,0x7ff},
    FULL(DEC(10),0x55),FULL(DEC(9),0x92),FULL(DEC(10),0x55),
    FULL(DEC(4),0x110),FULL(DEC(4),0x112),FULL(DEC(4),0x113),
    {DEC(11),1,1},FULL(DEC(0),0x3009),FULL(DEC(6),0x201),FULL(DEC(4),0x11b)
};
static const struct op stop[]={
    {DEC(4),0,12},{DEC(2),0x400,0x400},{DEC(0),0,15},{DEC(11),0,1},
    FULL(0x228a,0xf9f),{DEC(4),0,1},{DEC(4),0,2},{DEC(6),0,0xff00},
    {DEC(6),512,0xff00},{DEC(7),0xa8,255},{DEC(10),256,256},
    {DEC(8),4,7},FULL(0x2288,0),{DEC(13),0,1},{DEC(12),0,0x1055},
    {NCP(3),1,1},FULL(0x210a,0),FULL(0x211a,0),FULL(0x2116,0xcba0),
    {0x2108,0,1},{0x2112,0xdf,0xdf},{0x214c,0,255},WAIT(250)
};
static int sequence(struct r1_codec *c,const struct op *ops,size_t count){
    struct sound *s=c->io;
    for(size_t i=0;i<count;i++){
        struct op op=ops[i];
        if(!s->owned(s->ctx)) return -1;
        if(op.addr?s->pmic(s->ctx,op.addr,op.mask,op.value):c->delay_us(s->ctx,op.value)) return -1;
    }
    return 0;
}
int r1_lineout(struct r1_codec *c,unsigned pct) {
    if(!c || c->active==2 || c->retired || !c->clocks || !c->delay_us || !c->io || pct>100) return -1;
    struct sound *s=c->io;
    if(!s->owned || !s->amp || !s->pmic || !s->owned(s->ctx)) return -1;
    if(!pct && !c->active) return 0;
    if(!c->active && (s->amp(s->ctx,0) || !s->owned(s->ctx) || c->clocks(s->ctx,1) ||
       sequence(c,start,sizeof start/sizeof *start))) goto fail;
    if(r1_speaker(s,pct) || !s->owned(s->ctx)) goto fail;
    if(pct) {
        if(s->pmic(s->ctx,DEC(2),0x400,0)) goto fail;
    } else if(sequence(c,stop,sizeof stop/sizeof *stop) || !s->owned(s->ctx) ||
              c->clocks(s->ctx,0)) goto fail;
    c->active=pct!=0;
    return 0;
fail:
    /* Do not release an uncertain power domain back to another user. */
    if(s->owned(s->ctx)) (void)s->amp(s->ctx,0);
    c->retired=1;
    return -1;
}
#define ENC(n) (0x2188+2*(n))
static const struct op bias[]={
    {DEC(11),32,32},FULL(ENC(3),0),{DEC(12),0x100,0x2500},{DEC(12),0x2500,0x2500},
    FULL(0x2146,0x402),FULL(0x2146,0x402),FULL(0x2146,0x400),FULL(0x2146,0x401),
    FULL(0x2148,0x100),{ENC(8),0,0xff00},{ENC(8),0x21,255}
};
static const struct op uplink[]={
    {0x2112,0x8000,0xdfbf},FULL(0x2110,0),{0x2108,1,1},FULL(0x2134,0),
    {0x214c,0x3100,0xff00},FULL(0x210c,0),FULL(0x210e,1)
};
static const struct op release_mics[]={
    {0x210e,0,1},{0x214c,0x3000,0xff00},{0x2108,0,1},{0x2112,0xbf,0xbf},{0x2112,32,32},
    {ENC(1),0,0xf000},{ENC(1),0,0xff9},{ENC(1),0,4},
    {ENC(0),0,0xf000},{ENC(0),0,0xff9},{ENC(0),0,4},FULL(ENC(8),0),
    FULL(0x2146,0x2060),FULL(0x2146,0x2062),FULL(0x2146,0x2062),FULL(0x2146,0x2062),
    {DEC(12),0,0x2500},FULL(ENC(3),0),{DEC(11),0,32}
};
#define RUN(ops) sequence(c,ops,sizeof ops/sizeof *ops)
static int adc(struct r1_codec *c,int right,int (*read_pmic)(void *,unsigned)) {
    struct sound *s=c->io;
    unsigned r=ENC(right);
    const struct op pre[]={{r,4,4},{r,right?0xc1:0x41,0xc1},WAIT(1000),
                            {r,0x5000,0xf000},WAIT(500)};
    const struct op reset[]={{r,0,0x1000},{r,0x1000,0x1000}};
    const struct op end[]={WAIT(500),{r,0,4}};
    if(RUN(pre)) return -1;
    for(int retry=0;retry<2;retry++) {
        if(!s->owned(s->ctx)) return -1;
        int sample=read_pmic(s->ctx,ENC(11));
        if(sample<0 || sample>65535) return -1;
        unsigned rc=(sample>>(right?8:0))&31;
        if(rc && rc!=31) return RUN(end);
        if(retry || RUN(reset)) return -1;
    }
    return -1;
}
int r1_record_route(struct r1_codec *c,int enable,int (*read_pmic)(void *,unsigned)) {
    if(!c || !c->io || !c->clocks || !c->delay_us || c->retired || c->active==1 ||
       (enable!=0 && enable!=1) || (enable && !read_pmic)) return -1;
    struct sound *s=c->io;
    if(!s->owned || !s->pmic || !s->owned(s->ctx)) return -1;
    if(c->active==enable*2) return 0;
    if(enable) {
        if(c->clocks(s->ctx,1)) {c->retired=1;return -1;}
        if(!RUN(bias) && !r1_mics(s,12,12) && !adc(c,0,read_pmic) &&
           !RUN(uplink) && !adc(c,1,read_pmic)) {
            c->active=2;return 0;
        }
    }
    /* Release bias on a failed start as well as on an explicit stop. */
    if(RUN(release_mics) || !s->owned(s->ctx) || c->clocks(s->ctx,0)) {
        c->retired=1;return -1;
    }
    c->active=0;
    return enable?-1:0;
}
