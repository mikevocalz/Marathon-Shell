#ifndef R1_CAMERA_DMA_H
#define R1_CAMERA_DMA_H
#include "capture.h"

/* One exclusive CAMSV0 owner. The board service must establish the
 * actual writer port, isolate its translation and check for faults.
 * No port is inferred from the address or the Linux allocation tag.
 * map returns positive on clean refusal, negative on uncertain state.
 * fence drains writes, unmap retires translation and invalidates the
 * device TLB. All three are bounded and synchronous. */
struct r1_cam_m4u {
  void *ctx;
  int (*map)(void *, uint64_t physical, size_t bytes, uint64_t *iova);
  int (*fence)(void *, uint64_t iova, size_t bytes);
  int (*unmap)(void *, uint64_t iova, size_t bytes);
};
struct r1_dma {
  struct r1_cam_m4u service;
  void *cpu;
  uint64_t iova;
  int quarantined;
};
/* Zero initialize. Never copy while live. On quarantine keep the process,
 * allocation, service and exclusive lease until independent recovery.
 * sync follows CAMSV stop and IRQ fence. close requires proven idle. */
int r1_dma_open(struct r1_dma *, const struct r1_cam_m4u *, struct r1_cam_memory *);
int r1_dma_sync(struct r1_dma *);
int r1_dma_close(struct r1_dma *, int quarantine);
#endif
