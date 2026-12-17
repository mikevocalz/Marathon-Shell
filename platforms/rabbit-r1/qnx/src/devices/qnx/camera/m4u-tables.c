#include "m4u-tables.h"
#include <string.h>

/* MT6765 M4U 2.0 nonsecure page tables with uncached 4 KiB leaves.
 * Accept only contiguous, pinned allocations from the new QNX bank.
 * No high-address remap mode, existing table reuse or device activation. */
static int inside(uint64_t start, size_t len) {
    return start>=0x60000000 && start<=0x70000000-len;
}
int camera_prepare_tables(struct camera_tables *t, uint64_t table_pa,
                          uint64_t buffer_pa, uint32_t iova, int mode4g) {
    if (!t || mode4g || (table_pa&16383) || (buffer_pa&4095) ||
        !inside(table_pa,sizeof *t) || !inside(buffer_pa,R1_CAM_DMA) ||
        (table_pa<buffer_pa+R1_CAM_DMA && buffer_pa<table_pa+sizeof *t) ||
        !iova || (iova&0xfffff) || iova>UINT32_MAX-(R1_CAM_DMA-1)) return -1;
    memset(t,0,sizeof *t);
    for (unsigned j=0;j<R1_L2_COUNT;j++) {
        uint32_t l2=(uint32_t)table_pa+offsetof(struct camera_tables,pages)+j*1024;
        t->directory[(iova>>20)+j]=l2|9u;
    }
    for (unsigned j=0;j<R1_CAM_DMA/4096;j++)
        t->pages[j/256][j%256]=((uint32_t)buffer_pa+j*4096)|2u;
    return 0;
}
