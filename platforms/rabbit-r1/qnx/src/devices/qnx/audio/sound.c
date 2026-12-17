#include "sound.h"
#include <string.h>
/* MT6357 ZCD_CON1 paired line outputs, AUDENC_ANA_CON0/1. Keep other fields intact.
 * Hardware gain capped at Rabbit's -2dB. Zero turns the amplifier off. */
static int owner(struct sound *s) {return s && s->owned && s->owned(s->ctx)==1;}
int r1_speaker(struct sound *s,unsigned pct) {
    if(!owner(s) || !s->amp || !s->pmic || pct>100) return -1;
    if(s->amp(s->ctx,0)) return -1;
    unsigned gain=pct?18-(pct*8/100):31;
    if(!owner(s) || s->pmic(s->ctx,0x228a,0xf9f,(gain<<7)|gain)) return -1;
    if(pct && (!owner(s) || s->amp(s->ctx,1))) {
        if(owner(s)) s->amp(s->ctx,0);
        return -1;
    }
    return 0;
}
int r1_mics(struct sound *s,unsigned a,unsigned b) {
    if(!owner(s) || !s->pmic || a>24 || b>24 || a%6 || b%6) return -1;
    if(s->pmic(s->ctx,0x2188,0x700,(a/6)<<8) || !owner(s) ||
       s->pmic(s->ctx,0x218a,0x700,(b/6)<<8)) return -1;
    return 0;
}
static int reg(struct sound *s,unsigned addr,uint32_t *v,int write) {
    return !owner(s) || !s->afe || s->afe(s->ctx,addr,v,write);
}
/* Pinned contiguous noncached PCM16, DL1 mono, VUL interleaved AIN0/AIN2.
 * Caller owns clocks and the DMA allocation. Never alter a running ring. */
int r1_pcm_prepare(struct sound *s,struct pcm *p,uint32_t base,uint32_t bytes,
                   unsigned rate,int capture) {
    uint32_t active=0,high=0;
    if(!p || !base || (base&63) || (bytes&63) || bytes<1024 || bytes>262144 ||
       base>UINT32_MAX-(bytes-1) || (capture!=0 && capture!=1) ||
       (rate!=16000 && rate!=48000 && !(capture && rate==24000)) ||
       reg(s,0x10,&active,0) || (active&~1u)) return -1;
    unsigned addr=capture?0x80:0x40,msb=capture?0xb30:0xb00;
    uint32_t end=base+bytes-1,lo=0,hi=0;
    if(reg(s,msb,&high,1) || reg(s,msb+8,&high,1) ||
       reg(s,addr,&base,1) || reg(s,addr+8,&end,1) ||
       reg(s,addr,&lo,0) || reg(s,addr+8,&hi,0) || lo!=base || hi!=end) return -1;
    *p=(struct pcm){base,bytes,0,rate,capture?4u:2u,capture?rate*60/1000:0,capture};
    return 0;
}
/* Poll more often than one ring duration. A missing pointer is not progress. */
int r1_pcm_progress(struct sound *s,struct pcm *p,unsigned *frames) {
    uint32_t ptr=0;
    if(!p || !frames || !p->frame || reg(s,p->capture?0x8c:0x44,&ptr,0) ||
       ptr<p->base || ptr-p->base>=p->bytes || ptr%p->frame) return -1;
    unsigned pos=ptr-p->base;
    *frames=((pos+p->bytes-p->last)%p->bytes)/p->frame;
    p->last=pos;
    return 0;
}
void r1_pcm_settle(struct pcm *p,int16_t *data,unsigned frames) {
    if(!p || !p->capture || !data) return;
    unsigned skip=frames<p->settle?frames:p->settle;
    memset(data,0,skip*p->frame);
    p->settle-=skip;
}

#include <stdatomic.h>
int r1_stream_bind(struct sound *s,struct r1_stream *stream,const struct pcm *p,
                   void *mapping,unsigned bytes,uint64_t now) {
    uint32_t active=0;
    if(!stream || !p || !mapping || !p->base || p->last || bytes!=p->bytes ||
       bytes<1024 || bytes>262144 || (bytes&63) || (p->base&63) ||
       (p->capture!=0 && p->capture!=1) || p->frame!=(p->capture?4u:2u) ||
       (p->rate!=16000 && p->rate!=48000 && !(p->capture && p->rate==24000)) ||
       reg(s,0x10,&active,0) || (active&~1u) || !owner(s)) return -1;
    memset(mapping,0,bytes);
    atomic_thread_fence(memory_order_seq_cst);
    *stream=(struct r1_stream){*p,mapping,now};
    return 0;
}
int r1_stream_pump(struct sound *s,struct r1_stream *stream,int16_t *samples,
                   unsigned capacity,uint64_t now) {
    if(!stream || !stream->mapped) return -1;
    struct pcm *p=&stream->ring;
    unsigned start=p->last,frames=0;
    /* Leave at least half a ring between CPU and DMA. A wrapped cursor can
     * look stationary after a stall, so check wall time before cursor math. */
    uint64_t limit=(uint64_t)p->bytes*500000/(p->frame*p->rate);
    if(now<stream->last_us || now-stream->last_us>=limit ||
       r1_pcm_progress(s,p,&frames) || frames*p->frame>=p->bytes/2 ||
       (capacity && !samples) || (p->capture && frames>capacity) || !owner(s)){
        stream->mapped=NULL;
        return -1;
    }
    stream->last_us=now;
    unsigned used=capacity<frames?capacity:frames;
    unsigned bytes=used*p->frame,remaining=frames*p->frame;
    unsigned char *app=(unsigned char *)samples;
    atomic_thread_fence(memory_order_seq_cst);
    while(remaining){
        unsigned chunk=p->bytes-start;
        if(chunk>remaining) chunk=remaining;
        unsigned n=bytes<chunk?bytes:chunk;
        unsigned char *dma=stream->mapped+start;
        if(n){
            if(p->capture) memcpy(app,dma,n);
            else memcpy(dma,app,n);
            app+=n;
        }
        if(!p->capture && chunk>n) memset(dma+n,0,chunk-n);
        remaining-=chunk;
        bytes-=n;
        start=0;
    }
    atomic_thread_fence(memory_order_seq_cst);
    if(p->capture) r1_pcm_settle(p,samples,used);
    return (int)used;
}
