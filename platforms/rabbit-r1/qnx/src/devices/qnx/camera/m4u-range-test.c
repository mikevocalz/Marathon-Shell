#include "m4u-range.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t regs[1024],ticks,mode;
static uint64_t us(void) {
    if (++ticks==4 && mode!=1) {
        assert(regs[0x38/4]==3 && regs[0x24/4]==0x84000000 &&
               regs[0x28/4]==0x84800000 && regs[0x20/4]==1);
        regs[0x12c/4]=1;
        if(mode==2) regs[0x134/4]=1;
        if(mode==3) regs[0]=0;
    }
    return ticks;
}
int main(void) {
    struct r1_m4u_range r={regs,0x60000000,0x84000000,us};
    for(mode=0;mode<6;mode++) {
        memset(regs,0,sizeof regs);
        regs[0]=r.root_pa; ticks=0;
        if(mode==4) regs[0x12c/4]=1;
        if(mode==5) regs[0x130/4]=1;
        assert(r1_m4u_invalidate(&r,r.reserved_start,0x847fffff)==(mode?-1:0));
        if(mode>=4) assert(!ticks && !regs[0x20/4]);
        if(!mode) assert(!regs[0x12c/4]);
    }
    puts("PASS M4U range invalidation, deadline, fault, root replacement and stale completion");
}
