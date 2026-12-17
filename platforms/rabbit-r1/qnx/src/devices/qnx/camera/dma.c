#include "dma.h"
#if defined(R1_CAMERA_DMA)
#if !defined(__QNXNTO__) || !defined(__aarch64__) || defined(R1_DMA_MODEL)
#error Physical DMA requires QNX AArch64 without model hooks
#endif
#include <sys/mman.h>
static void *allocate(void) {
  void *p = mmap(NULL, R1_CAM_DMA, PROT_READ | PROT_WRITE | PROT_NOCACHE,
                 MAP_SHARED | MAP_PHYS | MAP_ANON, NOFD, 0);
  return p == MAP_FAILED ? NULL : p;
}
static int resolve(void *p, uint64_t *pa, size_t *bytes) {
  off64_t offset;
  if (mem_offset64(p, NOFD, R1_CAM_DMA, &offset, bytes) || offset <= 0) return -1;
  *pa = (uint64_t)offset;
  return 0;
}
static int release(void *p) { return munmap(p, R1_CAM_DMA); }
static void barrier(void) { __asm__ volatile("dsb sy" ::: "memory"); }
#elif defined(R1_DMA_MODEL)
extern void *r1_model_alloc(void);
extern int r1_model_resolve(void *, uint64_t *, size_t *);
extern int r1_model_free(void *);
#define allocate r1_model_alloc
#define resolve r1_model_resolve
#define release r1_model_free
static void barrier(void) {}
#else
int r1_dma_open(struct r1_dma *d, const struct r1_cam_m4u *s, struct r1_cam_memory *m) {
  (void)d; (void)s; (void)m; return -1;
}
int r1_dma_sync(struct r1_dma *d) { (void)d; return -1; }
int r1_dma_close(struct r1_dma *d, int q) { (void)d; (void)q; return -1; }
#endif

#if defined(R1_CAMERA_DMA) || defined(R1_DMA_MODEL)
#include <string.h>
static int retain(struct r1_dma *d) {
  d->quarantined = 1;
  return -1;
}
static int discard(struct r1_dma *d) {
  if (release(d->cpu)) return retain(d);
  *d = (struct r1_dma){0};
  return 0;
}
int r1_dma_open(struct r1_dma *d, const struct r1_cam_m4u *s, struct r1_cam_memory *m) {
  if (!d || d->cpu || d->quarantined || !s || !s->map || !s->fence ||
      !s->unmap || !m || m->cpu || m->iova || m->bytes) return -1;
  void *p = allocate();
  if (!p) return -1;
  *d = (struct r1_dma){.service = *s, .cpu = p};
  uint64_t pa = 0;
  size_t bytes = 0;
  if (resolve(p, &pa, &bytes) || bytes < R1_CAM_DMA || !pa ||
      (pa & (R1_CAM_PAGE - 1)) || pa > UINT64_MAX - (R1_CAM_DMA - 1)) {
    discard(d);
    return -1;
  }
  memset(p, 0, R1_CAM_DMA);
  barrier();
  int rc = s->map(s->ctx, pa, R1_CAM_DMA, &d->iova);
  if (rc < 0) return retain(d);
  if (rc > 0) {
    discard(d);
    return -1;
  }
  if (!d->iova || (d->iova & (R1_CAM_PAGE - 1)) ||
      d->iova > UINT32_MAX - (R1_CAM_DMA - 1)) {
    if (s->unmap(s->ctx, d->iova, R1_CAM_DMA)) return retain(d);
    discard(d);
    return -1;
  }
  m->cpu = p;
  m->iova = d->iova;
  m->bytes = R1_CAM_DMA;
  return 0;
}
int r1_dma_sync(struct r1_dma *d) {
  if (!d || !d->cpu || d->quarantined) return -1;
  if (d->service.fence(d->service.ctx, d->iova, R1_CAM_DMA)) return retain(d);
  barrier();
  return 0;
}
int r1_dma_close(struct r1_dma *d, int quarantine) {
  if (!d || d->quarantined) return -1;
  if (!d->cpu) return 0;
  if (quarantine || r1_dma_sync(d)) return retain(d);
  if (d->service.unmap(d->service.ctx, d->iova, R1_CAM_DMA)) return retain(d);
  return discard(d);
}
#endif
