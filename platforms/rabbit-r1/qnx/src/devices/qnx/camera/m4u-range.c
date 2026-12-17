#include "m4u-range.h"
#include "m4u-tables.h"
#include <stdatomic.h>
static void barrier(void) {
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    atomic_thread_fence(memory_order_seq_cst);
#endif
}
static int healthy(const struct r1_m4u_range *r) {
    return r->regs[0]==r->root_pa && !r->regs[0x130/4] && !r->regs[0x134/4];
}
/* MT6765 m4u_hw.c m4u_invalid_tlb rounds the last byte up to a page.
 * Never issue a global flush or consume another master's completion. */
int r1_m4u_invalidate(void *ctx,uint32_t start,uint32_t last) {
    struct r1_m4u_range *r=ctx;
    if (!r || !r->regs || !r->microseconds || !r->root_pa || (r->root_pa&0xffff) ||
        !start || start!=r->reserved_start || (start&0xfffff) || last<=start ||
        last-start!=(R1_L2_COUNT<<20)-1 || last==UINT32_MAX ||
        !healthy(r) || r->regs[0x12c/4]) return -1;
    uint64_t begin=r->microseconds();
    r->regs[0x38/4]=3;
    r->regs[0x24/4]=start;
    r->regs[0x28/4]=last+1;
    barrier();
    r->regs[0x20/4]=1;
    barrier();
    for (unsigned poll=0;poll<100000;poll++) {
        if (r->microseconds()-begin>=1000) return -1;
        uint32_t done=r->regs[0x12c/4];
        if (!done) continue;
        if (done!=1 || !healthy(r)) return -1;
        r->regs[0x12c/4]=0;
        barrier();
        return r->regs[0x12c/4] || !healthy(r) ? -1 : 0;
    }
    return -1;
}
