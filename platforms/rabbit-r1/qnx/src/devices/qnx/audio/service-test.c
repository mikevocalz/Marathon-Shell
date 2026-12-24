#include "service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture {uint64_t now;unsigned reg[1024];int on,clock,cut;};
static uint64_t clock_us(void *c){return ((struct fixture*)c)->now;}
static int owned(void *c){return !((struct fixture*)c)->cut;}
static int clock_out(void *c,int on){((struct fixture *)c)->clock=on;return 0;}
static int audio_pause(void *c,unsigned n){((struct fixture*)c)->now+=n;return 0;}
static int amp(void *c,int on){((struct fixture*)c)->on=on;return 0;}
static void cutoff(void *c){((struct fixture*)c)->cut=1;}
static int pmic(void *c,unsigned reg,unsigned mask,unsigned value){
    (void)c;assert(reg>=0x20b4 && reg<=0x228a && !(value&~mask));return 0;
}
static int reg(void *c,unsigned addr,uint32_t *value,int write){
    struct fixture *f=c;
    assert(addr<4096 && !(addr&3));
    if(write)f->reg[addr/4]=*value;
    else *value=f->reg[addr/4];
    return 0;
}
int main(void){
    struct fixture f={.now=4000000};
    struct sound io={&f,owned,pmic,amp,reg};
    int16_t ring[4096];
    struct audio_endpoint e={0};
    struct r1_audio_service s={.codec={&io,audio_pause,clock_out,0,0},.afe={.io=&io,.delay_us=audio_pause},
        .endpoint=&e,.physical=0x41000000,.bytes=8192,.dma=ring,.clock_us=clock_us,.cutoff=cutoff};
    assert(!audio_send(&e,1,50,4000));
    assert(!r1_audio_step(&s) && audio_status(&e,4000)==R1_READY);
    assert(!audio_status(&e,5000) && !audio_status(&e,3999));
    struct r1_audio_service idle=s;
    struct audio_endpoint disconnected=e;
    idle.endpoint=&disconnected;
    f.cut=1;
    assert(r1_audio_step(&idle)<0 && idle.failed && !f.on && !f.clock);
    assert(audio_status(&disconnected,4000)==R1_FAILED);
    assert(!audio_send(&disconnected,R1_PREVIEW,50,4000));
    f.cut=0;
    assert(!audio_send(&e,1,101,4000) && !audio_send(&e,4,50,4000));
    /* App sound is refused while the board offers no channel for it. */
    assert(audio_send(&e,R1_STREAM,50,4000) && !r1_audio_step(&s) && !s.kind && !f.on);
    assert(audio_send(&e,R1_PREVIEW,50,4000));
    assert(!r1_audio_step(&s) && f.on && f.clock);
    unsigned pos=0,peak=0,nonzero=0;
#ifdef SAVE_SAMPLES
    FILE *out=fopen("preview.raw","wb"); assert(out);
#endif
    while(s.kind){
        for(unsigned i=0;i<240;i++,pos++){
            int16_t sample=ring[pos%4096];
#ifdef SAVE_SAMPLES
            assert(fwrite(&sample,2,1,out)==1);
#endif
            unsigned absval=sample<0?-sample:sample;
            if(absval>peak) peak=absval;
            if((pos>=7200 && pos<9600) || pos>=16800) assert(!sample);
            if(sample) nonzero++;
        }
        f.now+=5000;
        f.reg[0x44/4]=s.physical+(pos%4096)*2;
        assert(!r1_audio_step(&s) && pos<18000);
    }
#ifdef SAVE_SAMPLES
    fclose(out);
#endif
    assert(!f.clock && !f.on && peak==2048 && nonzero>13000);
    assert(audio_send(&e,R1_TIMER,80,f.now/1000));
    assert(!r1_audio_step(&s) && f.on);
    assert(audio_send(&e,R1_QUIET,0,f.now/1000));
    assert(!r1_audio_step(&s) && !f.on && !f.clock);
    assert(audio_send(&e,R1_TIMER,20,f.now/1000));
    f.now+=600000;
    assert(!r1_audio_step(&s) && !s.kind);
    static struct pcm_channel app;
    s.app=&app;
    int16_t loud[4800];
    for(unsigned i=0;i<4800;i++) loud[i]=10000;
    assert(pcm_write(&app,loud,4800)==4800);
    pos=0;f.reg[0x44/4]=s.physical;
    assert(audio_send(&e,R1_STREAM,50,f.now/1000) && !r1_audio_step(&s) && s.kind==R1_STREAM && f.on);
    /* Sound from before the start is dropped, and the ring begins silent. */
    assert(!pcm_peek(&app,loud,1));
    for(unsigned i=0;i<4096;i++) assert(!ring[i]);
    unsigned heard=0,sent=0,wrong=0;
    for(unsigned step=0;step<100;step++){
        if(sent<9600) sent+=pcm_write(&app,loud,240);
        for(unsigned i=0;i<240;i++,pos++){
            int16_t sample=ring[pos%4096];
            /* Half volume from the start, a quarter after the change below. */
            if(sample==5000 || sample==2500) heard++;
            else if(sample) wrong++;
        }
        if(step==20) assert(audio_send(&e,R1_STREAM,25,f.now/1000));
        f.now+=5000;
        f.reg[0x44/4]=s.physical+(pos%4096)*2;
        assert(!r1_audio_step(&s) && s.kind==R1_STREAM && f.on);
    }
    /* Every frame was heard once: none lost, none repeated, silence after. */
    assert(sent==9600 && heard==9600 && !wrong && app.head==app.tail);
    for(unsigned step=0;step<500 && s.kind;step++){
        pos+=240;f.now+=5000;
        f.reg[0x44/4]=s.physical+(pos%4096)*2;
        assert(!r1_audio_step(&s));
    }
    assert(!s.kind && !f.on && !f.clock);
    /* A full channel refuses more and never overwrites. An impossible count is silence. */
    for(unsigned i=0;i<4;i++) (void)pcm_write(&app,loud,4800);
    assert(app.head-app.tail==R1_PCM_FRAMES && !pcm_write(&app,loud,1));
    app.head+=5;
    assert(!pcm_peek(&app,loud,1) && !pcm_write(&app,loud,1));
    app.head=app.tail=0;
    assert(audio_send(&e,R1_TIMER,30,f.now/1000) && !r1_audio_step(&s));
    f.now+=60000;
    assert(r1_audio_step(&s)<0 && !f.on && !f.clock && s.failed);
    assert(audio_status(&e,f.now/1000)==R1_FAILED);
    puts("PASS alert PCM, frame wrap, tone envelope, dismissal, app sound, level change, starvation, idle lease loss, expired requests and missed deadline");
    return 0;
}
