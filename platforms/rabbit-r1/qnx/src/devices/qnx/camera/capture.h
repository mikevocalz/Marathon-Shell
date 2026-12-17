#ifndef R1_CAMERA_CAPTURE_H
#define R1_CAMERA_CAPTURE_H
#include "preview.h"

enum {
  R1_CAMSV0 = 0x1a050000, R1_SENINF = 0x1a040000,
  R1_CAM_SLOTS = 3, R1_CAM_PAGE = 4096,
  R1_CAM_SLOT = (R1_LINES * R1_PITCH + 4095) & ~4095,
  R1_CAM_DMA = R1_CAM_SLOTS * R1_CAM_SLOT + R1_CAM_PAGE
};
enum r1_cam_result {
  R1_CAM_OK, R1_CAM_DISABLED, R1_CAM_INVALID, R1_CAM_BUSY, R1_CAM_SENSOR,
  R1_CAM_RECEIVER, R1_CAM_RESET, R1_CAM_QUEUE, R1_CAM_IRQ, R1_CAM_TIMEOUT,
  R1_CAM_SYNC, R1_CAM_QUARANTINED
};

struct r1_cam_memory {
  volatile uint32_t *camsv, *seninf; /* Device mappings, 4 and 32 KiB */
  uint64_t iova;                    /* Verified CAMSV0 mapping, never a CPU PA */
  const uint8_t *cpu;
  size_t bytes;
};

/* All callbacks are synchronous and bounded. Zero means success.
 * claim is exclusive and all-or-nothing. Supply fresh powered standby,
 * clocks, IRQ, reset-state CAMSV0, and zeroed DMA prepared for device writes.
 * receiver configures and calibrates CSI2A/B, SENINF5 and mux 2.
 * irq(mask=0) drains old events before VF. Otherwise wait for a fresh
 * requested event or error, returning all accumulated bits, including
 * errors. Return positive on timeout, negative on transport failure.
 * irq_fence checks late errors before reset. sync_cpu drains DMA and
 * synchronizes CPU access.
 * finish always consumes the lease. With quarantine set, retain exclusion
 * and pin DMA until board recovery proves the engine stopped. Otherwise
 * unwind routing, power and mappings. See README for provider requirements. */
struct r1_cam_owner {
  void *ctx;
  int (*claim)(void *, struct r1_cam_memory *);
  int (*i2c)(void *, uint8_t addr7, const uint8_t *tx, unsigned n,
             uint8_t *rx_byte, unsigned timeout_us);
  int (*receiver)(void *);
  int (*delay_us)(void *, unsigned);
  int (*irq)(void *, uint32_t mask, unsigned timeout_ms, uint32_t *bits);
  int (*irq_fence)(void *);
  int (*sync_cpu)(void *);
  void (*finish)(void *, int quarantine);
};

/* One synchronous preview. Output is caller-owned, disjoint from all
 * mappings and the provider, valid only on R1_CAM_OK. */
enum r1_cam_result r1_capture(const struct r1_cam_owner *owner,
                              uint32_t *rgba, size_t pixels);
#endif
