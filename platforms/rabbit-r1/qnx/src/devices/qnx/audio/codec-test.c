#include "codec.h"
#include <stdio.h>
#include <assert.h>
struct fixture {int clock,amp,fail,n,delay;unsigned gain;};
static int owns(void *ctx){return ctx!=NULL;}
static int write_reg(void *ctx,unsigned reg,unsigned mask,unsigned value){
    struct fixture *f=ctx;assert(f->clock && !(value&~mask));
    if(reg==0x228a) f->gain=value;
    return ++f->n==f->fail;
}
static int amp(void *ctx,int on){
    struct fixture *f=ctx;
    assert(!on || (f->clock && f->gain==0x50a));f->amp=on;return 0;
}
static int clocks(void *ctx,int on){
    struct fixture *f=ctx;
    assert(!f->amp);f->clock=on;return 0;
}
static int delay(void *ctx,unsigned us){((struct fixture*)ctx)->delay+=us;return 0;}
static int trim(void *ctx,unsigned reg){
    assert(reg==0x219e);return ((struct fixture*)ctx)->fail<0?0:0x0b0d;
}
int main(void) {
    struct fixture f={0};struct sound s={&f,owns,write_reg,amp,NULL};
    struct r1_codec c={&s,delay,clocks,0,0};
    assert(!r1_lineout(&c,100) && f.amp && f.clock && f.delay==850);
    assert(!r1_lineout(&c,0) && !f.amp && !f.clock);
    int n=f.n;
    for(int i=1;i<=n;i++){
        f=(struct fixture){.fail=i};c.active=c.retired=0;
        assert(r1_lineout(&c,100) || r1_lineout(&c,0));
        assert(c.retired && !f.amp && r1_lineout(&c,100));
    }
    f=(struct fixture){0};c.active=c.retired=0;
    assert(!r1_record_route(&c,1,trim) && c.active==2 && f.delay==4000);
    assert(r1_lineout(&c,100)<0 && !f.amp);
    assert(!r1_record_route(&c,0,NULL) && !f.clock && !c.active);
    f=(struct fixture){.fail=-1};
    assert(r1_record_route(&c,1,trim)<0 && !f.clock && !c.active);
    puts("PASS AIN0/AIN2 DCC, trim failure, bias release and playback exclusion");
    printf("PASS MT6357 speaker sequencing, both gain fields and %d register faults\n",n);
}
