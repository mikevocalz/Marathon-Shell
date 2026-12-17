#ifndef R1_M4U_SERVICE_H
#define R1_M4U_SERVICE_H
#include "dma.h"
#include "m4u-tables.h"
/* The system owner holds the shared root lock and reserves the entire
 * aligned IOVA range until unmap. Both mappings must be pinned, noncached
 * and disjoint. owner() verifies the root, bank mode and live larb route.
 * drain() waits for writes and checks faults. invalidate() is synchronous.
 * No transfer of ownership on failure after publication. */
struct camera_domain {
    void *ctx;
    volatile uint32_t *root;
    struct camera_tables *scratch;
    uint64_t scratch_pa;
    uint32_t iova;
    int (*owner)(void *);
    int (*drain)(void *);
    int (*invalidate)(void *,uint32_t,uint32_t);
    int live, poisoned;
};
int camera_domain_bind(struct camera_domain *,struct r1_cam_m4u *);
#endif
