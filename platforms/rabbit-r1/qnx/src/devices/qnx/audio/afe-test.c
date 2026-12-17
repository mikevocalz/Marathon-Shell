#include "afe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct mock {uint32_t regs[1024]; unsigned calls,fail,delay,lost,stuck;};
static int owned(void *c){return !((struct mock *)c)->lost;}
static int access_reg(void *c,unsigned r,uint32_t *v,int write){
    struct mock *m=c;
    assert(!(r&3) && r<4096);
    if(write) m->regs[r/4]=*v;
    else *v=(r==0x2ec && m->stuck)?1:m->regs[r/4];
    return ++m->calls==m->fail;
}
static int dwell(void *c,unsigned us){
    assert(us==10 || us==125);
    ((struct mock *)c)->delay+=us;
    return 0;
}
static int one_route(int cap,unsigned fail,int fault){
    struct mock m={0};
    struct sound io={.ctx=&m,.owned=owned,.afe=access_reg};
    struct r1_afe a={.io=&io,.delay_us=dwell};
    struct pcm p;
    struct r1_stream stream;
    int16_t buf[2048];
    m.regs[0x14/4]=0x80000000;
    m.regs[0x440/4]=0x80;
    assert(!r1_pcm_prepare(&io,&p,0x41000000,sizeof buf,48000,cap));
    assert(!r1_stream_bind(&io,&stream,&p,buf,sizeof buf,0));
    m.calls=0;m.fail=fail;
    if(fault==1) m.regs[4]=2;
    if(fault==2) m.regs[cap?0xb30/4:0xb00/4]=1;
    struct mock before=m;
    int rc=r1_afe_start(&a,&stream);
    if(fail || fault==1 || fault==2){
        assert(rc && !a.running && !a.quarantined && !a.count);
        assert(!memcmp(before.regs,m.regs,sizeof m.regs));
        return 0;
    }
    unsigned calls=m.calls;
    assert(!rc && a.running && r1_afe_start(&a,&stream));
    assert(m.regs[4]==(cap?9u:3u) && m.regs[0x124/4]==1);
    assert(m.regs[5]==(cap?0x800a0000:0x8020000a));
    if(cap) assert(m.regs[0x440/4]==8 && m.regs[0x444/4]==16 && m.regs[0x114/4]==0x60401);
    else assert(m.regs[0x2c/4]==32 && m.regs[0x4c0/4]==64 && m.regs[0x108/4]==0x83001803);
    if(fault==3) m.lost=1;
    if(fault==4) m.stuck=1;
    if(fault==5) m.fail=m.calls+2;
    if(fault){
        assert(r1_afe_stop(&a) && a.quarantined && a.count && r1_afe_start(&a,&stream));
    } else {
        assert(!r1_afe_stop(&a) && !a.count && !a.running && m.delay==125);
        assert(!memcmp(before.regs,m.regs,sizeof m.regs));
    }
    return (int)calls;
}
int main(void){
    int count=0;
    for(int cap=0;cap<=1;cap++){
        int n=one_route(cap,0,0);
        for(int i=1;i<=n;i++) one_route(cap,i,0);
        for(int i=1;i<=5;i++) one_route(cap,0,i);
        count+=n;
    }
    printf("PASS 48 kHz DL1 and VUL, %d startup faults, route restore and pinned DMA on uncertain shutdown\n",count);
    return 0;
}
