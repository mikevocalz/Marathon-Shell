#include "m4u-tables.h"
#include <assert.h>
#include <stdio.h>
static struct camera_tables t;
int main(void) {
    const uint32_t root=0x60000000, buffer=0x62000000, va=0x84000000;
    assert(camera_prepare_tables(&t,root,buffer,va,1));
    assert(camera_prepare_tables(&t,root,root+4096,va,0));
    assert(camera_prepare_tables(&t,root,buffer,0xfff00000,0));
    assert(camera_prepare_tables(&t,root,0x6ffff000,va,0));
    assert(camera_prepare_tables(&t,root,buffer,va+1,0));
    assert(!camera_prepare_tables(&t,root,buffer,va,0));
    for(unsigned i=0;i<4096;i++) {
        unsigned rel=i-(va>>20);
        assert(t.directory[i]==(rel<R1_L2_COUNT?root+16384+1024*rel+9:0));
    }
    for(unsigned i=0;i<R1_L2_COUNT*256;i++)
        assert(t.pages[i/256][i%256]==(i<R1_CAM_DMA/4096?buffer+4096*i+2:0));
    printf("PASS MT6765 detached camera map, %u pages, unused leaves inaccessible, 5 invalid layouts refused\n",R1_CAM_DMA/4096);
}
