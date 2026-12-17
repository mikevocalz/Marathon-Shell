#include "m4u-fault.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    const uint32_t v=0x84000000;
    for (unsigned id=0;id<4096;id++) {
        int port=camera_fault_port(0,1,v|2,id,v);
        int expected=(id>=0x1b0 && id<0x1bc)?43+(int)((id-0x1b0)/4):-1;
        assert(port==expected);
    }
    assert(camera_fault_port(0,1,v+R1_CAM_DMA+2,0x1b0,v)<0);
    assert(camera_fault_port(0,1,v,0x1b0,v)<0);
    assert(camera_fault_port(0,3,v+2,0x1b0,v)<0);
    assert(camera_fault_port(1,1,v+2,0x1b0,v)<0);
    assert(camera_fault_port(0,1,v+R1_CAM_DMA-4096+2,0x1b8,v)==45);
    puts("PASS camera M4U fault decoding across 4096 IDs, ownership range, read/write and ambiguity checks");
}
