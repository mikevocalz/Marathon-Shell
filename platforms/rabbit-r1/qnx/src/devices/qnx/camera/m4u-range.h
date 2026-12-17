#ifndef R1_M4U_RANGE_H
#define R1_M4U_RANGE_H
#include <stdint.h>
/* Called under the board owner's shared M4U register and page table lock.
 * Register mapping is valid only after acquisition of the power domain. */
struct r1_m4u_range {
    volatile uint32_t *regs;
    uint32_t root_pa, reserved_start;
    uint64_t (*microseconds)(void);
};
int r1_m4u_invalidate(void *, uint32_t, uint32_t);
#endif
