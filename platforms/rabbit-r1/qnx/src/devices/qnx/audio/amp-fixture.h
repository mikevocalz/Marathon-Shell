#pragma once
#include "amp-bus.h"
#include <assert.h>
#include <libfdt.h>
#include <stdio.h>
#include <string.h>
static _Alignas(4096) uint8_t page[4096];
static _Alignas(8) uint8_t tree[262144];
static struct state {
    unsigned reg[256],tx[2],n,commands,now,fail,delay,disabled,off;
} st;
static int ready(void *c){return c==&st && !st.disabled;}
static uint64_t tick(void *c){assert(c==&st);return ++st.now;}
static void disable(void *c){assert(c==&st);st.disabled++;}
static int amp_pause(void *c,unsigned us){assert(c==&st && us && us<=2000);st.now+=us;st.delay++;return 0;}
uint16_t r1_bus_model_read(void *p,unsigned off,unsigned width) {
    assert(ready(p) && off<256 && width==(off?2u:1u));
    if(!off){assert(st.reg[0x18]==2 && st.reg[0xf4]==16);st.reg[0xf4]=1;return 0x76;}
    return st.reg[off];
}
void r1_bus_model_write(void *p,unsigned off,unsigned width,uint16_t value) {
    assert(ready(p) && off<256 && width==(off?2u:1u));
    switch(off){
    case 0:assert(st.n<2);st.tx[st.n++]=value;return;
    case 4:assert(value==0xb0);break;
    case 12:assert(st.reg[12]==1 && value==1);st.reg[12]=0;return;
    case 0x38:assert(value==1);st.n=0;break;
    case 0x24:
        assert(value==1 && st.reg[4]==0xb0 && st.n==st.reg[0x14]);
        if(++st.commands==st.fail){st.reg[12]=3;return;}
        if(st.n==1){
            assert(st.reg[0x18]==2 && st.reg[0x44]==1 && !st.tx[0] && st.reg[0x10]==0x3a);
            st.reg[0xf4]=16;
        }else{
            assert(st.n==2 && st.reg[0x18]==1 && st.reg[0x10]==0x28 && st.tx[0]!=0xfe);
            if(st.tx[0]==1 && !st.tx[1]) st.off++;
        }
        st.reg[12]=1;return;
    case 0x10:case 0x14:case 0x18:case 0x44: break;
    default: assert(0);
    }
    st.reg[off]=value;
}
