#ifndef R1_CAMERA_IRQ_H
#define R1_CAMERA_IRQ_H
#include <stddef.h>
#include <stdint.h>

enum {
  R1_IRQ_SPI = 243, R1_IRQ_INTID = 32 + R1_IRQ_SPI,
  R1_IRQ_VSYNC = 1, R1_IRQ_DONE = 1 << 20, R1_IRQ_ERRORS = 0x30030,
  R1_IRQ_MAX_MS = 400
};

/* Board lease supplies verified device mappings, with clocks on throughout.
 * Resolve the logical vector from BSP routing independently. Only direct
 * INTID numbering is supported. Zero/unknown routing must not be guessed.
 * sysirq starts at 0x10200a80 and gicd at 0x0c000000, both read-only. */
struct r1_irq_route {
  const void *tree; /* trusted merged FDT */
  size_t tree_bytes;
  unsigned vector;
  uint64_t camsv_phys;
  volatile const uint32_t *camsv, *sysirq, *gicd;
  size_t camsv_bytes, sysirq_bytes, gicd_bytes;
};

/* Zero initialize. One dedicated capture worker owns this object and its
 * interrupt from open to close. Never copy, share, or recycle on failure. */
struct r1_cam_irq {
  volatile const uint32_t *regs;
  uint32_t errors;
  int id, masked, armed, failed, sealed, timed_out, done, stopped, checked;
};

int r1_irq_verify_fdt(const void *, size_t);

/* All return zero on success, negative on failure. Wait returns +1 on
 * deadline. Forward the owner's irq callback to wait with this context.
 * Drain once (0,0) before VF. Check after INT_EN off before reset.
 * Fence after stop before CPU cache sync.
 * Detach on the attaching worker before releasing clocks or mappings.
 * Retain the lease on quarantine or detach failure. */
int r1_irq_open(struct r1_cam_irq *, const struct r1_irq_route *);
int r1_irq_wait(void *, uint32_t mask, unsigned timeout_ms, uint32_t *bits);
int r1_irq_before_reset(struct r1_cam_irq *);
int r1_irq_fence(struct r1_cam_irq *);
int r1_irq_close(struct r1_cam_irq *);
#endif
