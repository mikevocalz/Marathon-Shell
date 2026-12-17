#include "dma.h"
#include <assert.h>
#include <string.h>

static uint8_t region[R1_CAM_DMA];
static unsigned freed, unmapped, fenced, mapped;
enum fault { OK, SHORT, REFUSE, UNKNOWN, ZERO, MISALIGNED, OVERFLOW, LATE, STUCK, FREE_FAIL, STOP };
static enum fault issue;
void *r1_model_alloc(void) {
  memset(region, 0xa5, sizeof region);
  return region;
}
int r1_model_resolve(void *p, uint64_t *pa, size_t *bytes) {
  assert(p == region);
  *pa = 0x81000000;
  *bytes = sizeof region - (issue == SHORT);
  return 0;
}
int r1_model_free(void *p) {
  assert(p == region && !freed++);
  return issue == FREE_FAIL;
}
static int map(void *ctx, uint64_t pa, size_t n, uint64_t *out) {
  assert(ctx == region && pa == 0x81000000 && n == sizeof region);
  assert(!mapped++ && !region[0] && !region[n-1]);
  *out = issue == ZERO ? 0 : issue == MISALIGNED ? 1 :
         issue == OVERFLOW ? 0xfffff000 : 0x400000;
  return issue == UNKNOWN ? -1 : issue == REFUSE;
}
static int fence(void *ctx, uint64_t io, size_t n) {
  assert(ctx == region && io == 0x400000 && n == sizeof region && !freed && !unmapped);
  ++fenced;
  return issue == LATE;
}
static int unmap(void *ctx, uint64_t io, size_t n) {
  assert(ctx == region && n == sizeof region && !unmapped++ && !freed);
  if (io == 0x400000) assert(fenced);
  return issue == STUCK;
}
int main(void) {
  struct r1_cam_m4u s = {region, map, fence, unmap};
  for (issue = OK; issue <= STOP; ++issue) {
    struct r1_dma d = {0};
    struct r1_cam_memory m = {0};
    mapped = fenced = unmapped = freed = 0;
    int rc = r1_dma_open(&d, &s, &m);
#ifndef R1_DMA_MODEL
    assert(rc && !mapped && !d.cpu && !m.cpu);
#else
    if (issue >= SHORT && issue <= OVERFLOW) {
      assert(rc && !m.cpu && !m.iova && !m.bytes);
      assert(mapped == (issue != SHORT) && freed == (issue != UNKNOWN));
      assert(unmapped == (issue >= ZERO) && d.quarantined == (issue == UNKNOWN));
    } else {
      assert(!rc && m.cpu == region && m.iova == 0x400000 && m.bytes == sizeof region);
      assert(r1_dma_open(&d, &s, &m));
      if (issue != STOP) assert(!!r1_dma_sync(&d) == (issue == LATE));
      assert(!!r1_dma_close(&d, issue == STOP) == (issue != OK));
      assert(freed == (issue == OK || issue == FREE_FAIL));
      assert(unmapped == (issue != LATE && issue != STOP));
      assert(d.quarantined == (issue != OK));
      assert(!!r1_dma_close(&d, 0) == (issue != OK));
    }
#endif
  }
}
