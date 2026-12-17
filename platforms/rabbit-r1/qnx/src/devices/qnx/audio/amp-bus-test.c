#include "amp-fixture.h"
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t size=fread(tree,1,sizeof tree,f);fclose(f);
    struct r1_amp a;
    struct amp_bus b={{page,0x11007000,4096,&st,ready,tick,0},amp_pause,disable,ready};
    assert(!r1_bind_amp(&a,&b,tree,size));
    assert(!r1_amp_profile(&a,1) && st.commands==39 && st.delay==1);
    assert(!r1_amp_profile(&a,0) && st.commands==41 && st.off==1);
    for(unsigned i=1;i<=39;i++){
        memset(&st,0,sizeof st);st.fail=i;b.bus.retired=0;
        assert(!r1_bind_amp(&a,&b,tree,size));
        assert(r1_amp_profile(&a,1) && st.commands==i && b.bus.retired && st.disabled);
    }
    memset(&st,0,sizeof st);b.bus.retired=0;
    int node=fdt_path_offset(tree,"/i2c0@11007000/aw87xxx_pa@58");
    assert(node>=0 && !fdt_setprop_inplace_u32(tree,node,"reg",0x14));
    assert(r1_bind_amp(&a,&b,tree,size)<0 && !st.commands);
    puts("PASS I2C0 amp ID, Music/Off, 39 NACKs, independent cutoff and touch address rejection");
}
