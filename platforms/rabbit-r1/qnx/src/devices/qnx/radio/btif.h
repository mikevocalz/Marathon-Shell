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
/* Put a cold, clocked BTIF into the state both Linux drivers use: handshake
 * on so the controller waits for a full FIFO, thresholds set, FIFOs empty,
 * DMA and interrupts off. Discards anything queued. Run it once, before the
 * first bind. Fails if the block does not hold the settings. */
int btif_prepare(volatile uint32_t *);
int btif_reset_pio(struct btif_port *, uint64_t);
int btif_patch_pio(struct btif_port *, const struct firmware_blob *, uint64_t);
#if defined(__QNXNTO__) && defined(__aarch64__)
/* Bind the owner's live, exclusive PIO mapping for both patch and reset.
 * No writes on bind. The owner must keep DMA and interrupts off. */
int btif_bind_mapped(struct btif_port *, void *, size_t, uint64_t);
int btif_patch_mapped(void *, size_t, const struct firmware_blob *, uint64_t);
#endif
#endif
