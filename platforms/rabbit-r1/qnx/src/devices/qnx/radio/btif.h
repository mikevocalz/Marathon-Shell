#ifndef R1_BTIF_H
#define R1_BTIF_H
#include "stp.h"
/* The board owner must already hold power, clocks and exclusive control
 * with interrupts disabled. The caller retains the mapping until drain. */
struct btif_port {
    void *base;
    uint32_t (*status)(void *);
    void (*put)(void *, uint8_t);
    uint8_t (*get)(void *);
    uint64_t (*now)(void *);
};
int btif_reset_pio(struct btif_port *, uint64_t);
int btif_patch_pio(struct btif_port *, const struct firmware_blob *, uint64_t);
#ifdef __QNXNTO__
int btif_patch_mapped(void *, size_t, const struct firmware_blob *, uint64_t);
#endif
#endif
