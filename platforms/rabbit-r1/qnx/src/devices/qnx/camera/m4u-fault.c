#include "m4u-fault.h"
int camera_fault_port(uint32_t l2, uint32_t main_status, uint32_t address,
                      uint32_t id, uint32_t owned_iova) {
    /* m4u/mt6765/m4u_platform.h assigns camera SOC0..2 to slave 0,
     * larb 3 ports 12..14. Reject multiple faults and non-writes. */
    uint32_t page=address&~4095u;
    if (l2 || main_status!=1 || !(address&2) || !owned_iova || (owned_iova&4095) ||
        owned_iova>UINT32_MAX-(R1_CAM_DMA-1) || page<owned_iova ||
        page-owned_iova>=R1_CAM_DMA || (id>>7)!=3) return -1;
    unsigned port=(id>>2)&31;
    return port>=12 && port<=14 ? (int)port+31 : -1;
}
