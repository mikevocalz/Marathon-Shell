#include "m4u-service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t root[4096];
static struct camera_tables tables;
static unsigned flush,fail,stalled;
static int owner(void *ctx) {return ctx!=root;}
static int fence(void *ctx) {assert(ctx==root);return stalled;}
static int inv(void *ctx,uint32_t start,uint32_t last) {
    assert(ctx==root && start==0x84000000 && last==0x847fffff);
    return ++flush==fail;
}
int main(void) {
    for (int fault=0;fault<6;fault++) {
        memset(root,0,sizeof root); root[0]=0x123; root[4095]=0x456;
        struct camera_domain d={root,root,&tables,0x60000000,0x84000000,owner,fence,inv,0,0};
        struct r1_cam_m4u s;
        assert(!camera_domain_bind(&d,&s));
        flush=stalled=0; fail=fault;
        uint64_t va=0;
        if(fault==3) root[0x847]=3;
        int rc=s.map(s.ctx,0x62000000,R1_CAM_DMA,&va);
        if(fault==3) {assert(rc>0 && !flush && !root[0x840] && root[0x847]==3); continue;}
        if(fault==1) {assert(rc<0 && d.live && d.poisoned && !va); continue;}
        assert(!rc && va==0x84000000 && flush==1 && !s.fence(s.ctx,va,R1_CAM_DMA));
        if(fault==4) root[0x841]=5;
        if(fault==5) stalled=1;
        rc=s.unmap(s.ctx,va,R1_CAM_DMA);
        if(fault) assert(rc<0 && d.live && d.poisoned);
        else assert(!rc && !d.live && !d.poisoned && flush==2 && !root[0x840] && !root[0x847]);
        assert(root[0]==0x123 && root[4095]==0x456);
    }
    puts("PASS shared M4U root preservation, collision, fence, ownership and both TLB failures");
}
