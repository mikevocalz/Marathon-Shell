#include "amp.h"
#include "profile.inc"
int r1_amp_profile(void *context,int enable) {
    struct r1_amp *a=context;
    if(!a || !a->owned || !a->read || !a->write || !a->delay_us || !a->disable ||
       !a->owned(a->ctx) || (enable!=0 && enable!=1)) return -1;
    uint8_t id=0;
    if(a->read(a->ctx,0x58,0,&id) || id!=0x76) {
        if(a->owned(a->ctx)) a->disable(a->ctx);
        return -1;
    }
    const uint8_t (*pairs)[2]=enable?music:off;
    unsigned count=enable?sizeof music/sizeof *music:sizeof off/sizeof *off;
    for(unsigned i=0;i<count;i++) {
        if(!a->owned(a->ctx)) return -1;
        uint8_t addr=pairs[i][0],value=pairs[i][1];
        if(addr==0xfe?a->delay_us(a->ctx,value*1000u):a->write(a->ctx,0x58,addr,value)) {
            if(a->owned(a->ctx)) {
                if(enable) (void)a->write(a->ctx,0x58,off[0][0],off[0][1]);
                if(a->owned(a->ctx)) a->disable(a->ctx);
            }
            return -1;
        }
    }
    return a->owned(a->ctx)?0:-1;
}
