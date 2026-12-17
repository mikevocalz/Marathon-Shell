#include "domain.h"
#include <assert.h>
#include <stdio.h>
#include <libfdt.h>
static _Alignas(8) unsigned char tree[262144];
struct sim {unsigned calls,fail,writes,emi,peri,sleep,bad,owned,protected,lag;};
static int held(void *ctx){return ((struct sim*)ctx)->owned;}
static int pool(void *ctx,uint64_t p,size_t n){
    assert((p==0xbf000000 && n==0x400000) || (p==0xbe000000 && n==0x300000));
    return ((struct sim*)ctx)->protected;
}
static int read32(void *ctx,uint32_t addr,uint32_t *v) {
    struct sim *s=ctx;
    if(++s->calls==s->fail) return -1;
    switch(addr) {
    case 0x18007000:*v=s->sleep?0x70000:0x30000;break;
    case 0x180b1010:*v=s->lag?0:0x10020300;if(s->lag)s->lag--;break;
    case 0x18002000:case 0x18002004:*v=s->bad?0x8a01:0x8a00;break;
    case 0x10001380:*v=s->emi;break;
    case 0x10001388:*v=s->peri;break;
    default:assert(0);
    }
    return 0;
}
static int write32(void *ctx,uint32_t addr,uint32_t v){
    struct sim *s=ctx;
    if(++s->calls==s->fail) return -1;
    s->writes++;
    if(addr==0x18007000) assert(v==0x30000);
    else if(addr==0x10001380) s->emi=v;
    else {assert(addr==0x10001388);s->peri=v;}
    return 0;
}
static int delay(void *c,unsigned us){struct sim *s=c;assert(us==1000 || us==20000);return ++s->calls==s->fail;}
static int run(struct sim *s,size_t n) {
    struct soc1_domain d={s,held,pool,read32,write32,delay,0,0,{0}};
    int result=soc1_domain_prepare(&d,tree,n);
    assert(d.ready==!result);
    if(s->calls) assert(soc1_domain_prepare(&d,tree,n)<0);
    return result;
}
int main(int argc,char **argv){
    assert(argc==3);
    for(int i=1;i<=2;i++){
        FILE *f=fopen(argv[i],"rb");assert(f);
        size_t n=fread(tree,1,sizeof tree,f);fclose(f);
        struct sim init={.emi=0xf0050000,.peri=0xa0001234,.owned=1,.protected=1,.lag=2},s=init;
        if(i==1){assert(run(&s,n)<0 && !s.calls);continue;}
        assert(!run(&s,n) && s.emi==0xf00500bf && s.peri==0xa0101234 && s.writes==3);
        unsigned total=s.calls;
        for(unsigned k=1;k<=total;k++){s=init;s.fail=k;assert(run(&s,n)<0 && s.calls==k);}
        s=init;s.owned=0;assert(run(&s,n)<0 && !s.calls);
        s=init;s.protected=0;assert(run(&s,n)<0 && !s.calls);
        s=init;s.sleep=1;assert(run(&s,n)<0 && s.writes==1);
        s=init;s.bad=1;assert(run(&s,n)<0 && s.writes==1);
        s=init;s.lag=11;assert(run(&s,n)<0 && s.writes==1);
        s=init;s.peri|=0x200000;assert(run(&s,n)<0 && s.writes==1);
        printf("PASS SOC1 reset lease, protected pools, sleep, E1 identity, mapping and %u I/O failures\n",total);
    }
}
