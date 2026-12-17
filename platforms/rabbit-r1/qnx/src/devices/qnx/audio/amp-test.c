#include "amp.h"
#include <assert.h>
#include <stdio.h>
struct fixture {int fail,ops,delay,off,disabled;uint8_t id;};
static int owned(void *p){return !((struct fixture*)p)->disabled;}
static int get(void *p,uint8_t a,uint8_t r,uint8_t *v){
    assert(a==0x58 && !r);*v=((struct fixture*)p)->id;return 0;
}
static int put(void *p,uint8_t a,uint8_t r,uint8_t v){
    struct fixture *f=p;assert(a==0x58 && r!=0xfe);
    if(r==1 && v==0) f->off++;
    return ++f->ops==f->fail;
}
static int delay(void *p,unsigned us) {
    struct fixture *f=p;assert(us==2000 && f->ops==5);
    f->delay++;return ++f->ops==f->fail;
}
static void disable(void *p){((struct fixture*)p)->disabled++;}
int main(void){
    struct fixture f={.id=0x76};
    struct r1_amp a={&f,owned,get,put,delay,disable};
    assert(!r1_amp_profile(&a,1) && f.ops==39 && f.delay==1 && !f.disabled);
    assert(!r1_amp_profile(&a,0) && f.off==1);
    for(int i=1;i<=39;i++){
        f=(struct fixture){.id=0x76,.fail=i};
        assert(r1_amp_profile(&a,1)<0 && f.off && f.disabled);
    }
    f=(struct fixture){.id=0x59};
    assert(r1_amp_profile(&a,1)<0 && !f.ops && f.disabled);
    puts("PASS AW87390 Music and Off, wrong ID and shutdown at all 39 failure points");
}
