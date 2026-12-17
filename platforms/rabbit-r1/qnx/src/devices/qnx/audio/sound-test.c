#include "sound.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct test {unsigned a[1024],p[0x2300]; int on,fail,lost;};
static int own(void *c){return !((struct test*)c)->lost;}
static int pmic(void *c,unsigned r,unsigned mask,unsigned v){
    struct test *t=c;
    t->p[r]=(t->p[r]&~mask)|(v&mask);return 0;
}
static int amp(void *c,int on){struct test *t=c;t->on=on;return on && t->fail;}
static int afe(void *c,unsigned r,uint32_t *v,int write){
    struct test *t=c;if(write)t->a[r/4]=*v;else *v=t->a[r/4];return 0;
}
int main(void){
    struct test t={0};struct sound s={&t,own,pmic,amp,afe};struct pcm p;
    assert(!r1_speaker(&s,100) && t.on && t.p[0x228a]==((10<<7)|10));
    assert(!r1_speaker(&s,0) && !t.on);
    t.fail=1;assert(r1_speaker(&s,50) && !t.on);
    assert(!r1_mics(&s,12,18) && t.p[0x2188]==512 && t.p[0x218a]==768);
    assert(r1_mics(&s,30,12) && r1_mics(&s,5,6));
    assert(r1_pcm_prepare(&s,&p,4096,4096,24000,0));
    for(int cap=0;cap<2;cap++){
        assert(!r1_pcm_prepare(&s,&p,4096,4096,48000,cap));
        unsigned n,r=(cap?0x8c:0x44)/4;
        t.a[r]=8192;assert(r1_pcm_progress(&s,&p,&n));
        t.a[r]=8128;assert(!r1_pcm_progress(&s,&p,&n) && n==4032/p.frame);
        t.a[r]=4160;assert(!r1_pcm_progress(&s,&p,&n) && n==128/p.frame);
    }
    int16_t data[6000];memset(data,1,sizeof data);r1_pcm_settle(&p,data,3000);
    assert(!data[5759] && data[5760] && !p.settle);
    struct r1_stream stream;
    int16_t ring[512],samples[512];
    for(int cap=0;cap<2;cap++){
        unsigned r=(cap?0x8c:0x44)/4;
        assert(!r1_pcm_prepare(&s,&p,4096,1024,16000,cap));
        assert(r1_stream_bind(&s,&stream,&p,ring,512,0));
        assert(!r1_stream_bind(&s,&stream,&p,ring,sizeof ring,0));
        for(unsigned step=1;step<=14;step++){
            unsigned start=stream.ring.last/2;
            for(unsigned i=0;i<192;i++){
                ring[(start+i)%512]=cap?(int16_t)(i+1):-1;
                samples[i]=cap?-1:(int16_t)(i+1);
            }
            t.a[r]=4096+(step*384)%1024;
            unsigned count=cap?96:160;
            assert(r1_stream_pump(&s,&stream,samples,count,step*(cap?6000:12000))==(int)count);
            for(unsigned i=0;i<192;i++){
                if(cap) assert(samples[i]==(step<=10?0:(int)i+1));
                else assert(ring[(start+i)%512]==(i<160?(int)i+1:0));
            }
        }
        assert(r1_stream_pump(&s,&stream,samples,192,500000)<0 && !stream.mapped);
        assert(!r1_stream_bind(&s,&stream,&p,ring,sizeof ring,0));
        t.a[r]=4096+128;
        if(cap) assert(r1_stream_pump(&s,&stream,samples,31,2000)<0);
        else {
            assert(!r1_stream_pump(&s,&stream,NULL,0,4000));
            t.lost=1;
            assert(r1_stream_pump(&s,&stream,samples,192,4500)<0);
            t.lost=0;
        }
        assert(!stream.mapped);
    }
    puts("PASS PCM wrap, short playback, silence, dual-mic settling, overrun, lost lease and stale cursor");
    t.lost=1;assert(r1_speaker(&s,20) && r1_mics(&s,12,12));
    puts("PASS DL1/VUL rings, gain, mute, dual mic settling, amplifier failure and ownership");
}
