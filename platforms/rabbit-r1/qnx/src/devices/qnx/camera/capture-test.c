#include "capture.h"
#include <assert.h>
#include <string.h>

#ifndef R1_CAMSV_MODEL
int main(void) {
  assert(r1_capture(NULL, NULL, 0) == R1_CAM_DISABLED);
}
#else
enum fault {
  GOOD, BUSY, BAD_IOVA, ALIAS, SHORT, ACTIVE, WRONG_ID, INIT_FAIL, ROUTE_FAIL,
  START_FAIL, DARK, LATCH, WRONG_SIZE, CSI_ERR, MUX_ERR, RESET_FAIL, QUEUE_FAIL,
  IRQ_FAIL, LATE_IRQ, NO_FRAME, STALE, DROP, COALESCE, NO_IDLE, NO_RESET,
  NO_STOP, NO_SYNC, FINAL_IRQ, FINAL_CSI, FINAL_MUX
};
static struct {
  enum fault fault;
  uint32_t c[1024], s[8192];
  unsigned claims, finished, quarantined, synced, writes, starts, stops;
  unsigned pushes, resets, done, vsync, polls, routed;
} h;
static uint8_t dma[R1_CAM_DMA];
static uint32_t out[R1_WIDTH * R1_HEIGHT];
#define BASE 0x48000000u
#define C(off) h.c[(off)/4]
#define S(off) h.s[(off)/4]
uint32_t r1_model_read(volatile uint32_t *r, unsigned off) {
  assert((off & 3) == 0 && h.claims == 1 && !h.finished);
  assert((r == h.c && off < sizeof h.c && off != 0x1c) ||
         (r == h.s && off < sizeof h.s));
  return r[off/4];
}
void r1_model_write(volatile uint32_t *r, unsigned off, uint32_t v) {
  (void)r1_model_read(r, off);
  if (r == h.s) {
    assert(off == 0x4a14 && v == UINT32_MAX && h.starts);
    if (h.fault != LATCH) S(off) = 0;
    return;
  }
  assert(off != 0x220 && h.starts == 1);
  C(off) = v;
  if (off == 0x20 && v == 1) {
    ++h.resets;
    if (!(h.fault == RESET_FAIL && h.resets == 1) &&
        !(h.fault == NO_RESET && h.resets == 2)) C(off) = 3;
  }
  if (off == 0x2c) {
    assert(h.pushes < 3 && C(0x118) == BASE + h.pushes * 2498560);
    assert(C(0xe04) == BASE + 3 * 2498560);
    ++h.pushes;
    if (h.fault != QUEUE_FAIL) ++C(0x114);
  }
  if (off == 0x504 && (v & 1)) {
    assert(C(0x18) == 0x1304b1 && C(0x30) == 0x8005);
    assert(C(0x508) == 1632u << 16 && C(0x50c) == 1224u << 16);
    assert(C(0x230) == 2039 && C(0x234) == 1223 && C(0x238) == 0x10307f8);
    assert(C(0x110) == 0x418000 && h.pushes == 3);
    C(0x53c) = 0x200;
  }
}
static int claim(void *p, struct r1_cam_memory *m) {
  assert(p == &h && !h.claims++);
  if (h.fault == BUSY) return -1;
  *m = (struct r1_cam_memory){h.c, h.s, BASE, dma, sizeof dma};
  if (h.fault == ALIAS) m->cpu = (const uint8_t *)out;
  if (h.fault == SHORT) --m->bytes;
  if (h.fault == BAD_IOVA) m->iova = 0xfffff000;
  C(0x10) = 0x40000000;
  C(0x20) = 2;
  C(0x53c) = 0x102;
  C(0x504) = h.fault == ACTIVE;
  return 0;
}
static int i2c(void *p, uint8_t addr, const uint8_t *tx, unsigned n,
               uint8_t *rx, unsigned timeout) {
  assert(p == &h && addr == 0x20 && timeout == 10000);
  unsigned reg = tx[0]*256u + tx[1];
  if (rx) {
    assert(n == 2 && (reg == 0xf17 || reg == 0xf16));
    *rx = reg == 0xf17 ? 8 : h.fault == WRONG_ID ? 0 : 0x46;
    return 0;
  }
  assert(n == 4);
  unsigned v = tx[2]*256u + tx[3];
  if (++h.writes == 1) assert(reg == 0x2000 && v == 0x987a);
  if (h.fault == INIT_FAIL && h.writes == 2) return -1;
  if (reg == 0xa00 && v) {
    assert(v == 256 && h.writes == 420 && h.routed);
    ++h.starts;
    if (h.fault == START_FAIL) return -1;
  } else if (reg == 0xa00 && h.starts) {
    ++h.stops;
    if (h.fault == NO_STOP) return -1;
  }
  return 0;
}
static int receiver(void *p) {
  assert(p == &h && h.writes == 380);
  ++h.routed;
  return h.fault == ROUTE_FAIL;
}
static int delay(void *p, unsigned us) {
  assert(p == &h && (us == 10 || us == 1000 || us == 10000));
  if (us == 1000 && ++h.polls && h.fault != DARK) {
    S(0x4a14) = h.fault == CSI_ERR || h.polls == 1 ? 0x9064 : 0x9044;
    S(0x2d14) = h.fault == WRONG_SIZE ? 1 : (1632u << 16) | 1224;
    S(0x2d08) = h.fault == MUX_ERR;
  }
  return 0;
}
static int irq(void *p, uint32_t mask, unsigned ms, uint32_t *bits) {
  assert(p == &h && ms == (mask ? 400u : 0u));
  *bits = mask;
  if (mask == 1) {
    assert(!(C(0x504) & 1) && ++h.vsync <= 10);
    if (h.fault != NO_IDLE) C(0x53c) = 0x100;
    if (h.fault == LATE_IRQ) *bits |= 0x10;
  } else if (mask) {
    assert(mask == 0x100000 && ++h.done <= 5);
    if (h.fault == NO_FRAME) return 1;
    if (h.fault == IRQ_FAIL) *bits |= 0x10000;
    if (h.fault != STALE) --C(0x114);
    if (h.fault == COALESCE) C(0x114) = 0;
    if (h.fault == DROP) C(0x114) |= 1 << 24;
  }
  return 0;
}
static int irq_fence(void *p) {
  assert(p == &h && h.vsync && h.resets == 1 && !C(0x18) && C(0x30));
  if (h.fault == FINAL_CSI) S(0x4a14) |= 0x20;
  if (h.fault == FINAL_MUX) S(0x2d08) |= 1;
  return h.fault == FINAL_IRQ;
}
static int sync_cpu(void *p) {
  assert(p == &h && h.stops && h.resets == 2 && !C(0x30) && !C(0x18));
  ++h.synced;
  memset(dma + 2 * R1_CAM_SLOT, 255, R1_CAM_SLOT);
  return h.fault == NO_SYNC;
}
static void finish(void *p, int quarantine) {
  assert(p == &h && !h.finished++);
  h.quarantined = quarantine;
}
static struct r1_cam_owner owner = {&h, claim, i2c, receiver, delay, irq,
                                    irq_fence, sync_cpu, finish};
static void check(enum fault fault, enum r1_cam_result expected) {
  memset(&h, 0, sizeof h);
  memset(out, 0, sizeof out);
  h.fault = fault;
  assert(r1_capture(&owner, out, R1_WIDTH * R1_HEIGHT) == expected);
  assert(h.finished == (fault != BUSY));
  assert(h.quarantined == (expected == R1_CAM_QUARANTINED));
  assert(h.stops == h.starts && h.starts <= 1);
  assert(h.synced == (expected == R1_CAM_OK || fault == NO_SYNC));
  if (fault <= WRONG_ID && fault != GOOD) assert(!h.writes);
  if (fault == DARK) assert(h.polls == 400);
  if (fault == NO_IDLE) assert(h.vsync == 10 && h.resets == 1);
  if (fault == STALE) assert(h.done == 5);
  for (unsigned i = 0; i < R1_WIDTH * R1_HEIGHT; ++i)
    assert(out[i] == (expected == R1_CAM_OK ? UINT32_MAX : 0));
}
int main(void) {
  assert(r1_capture(&owner, out, 1) == R1_CAM_INVALID && !h.claims);
  check(GOOD, R1_CAM_OK);
  check(BUSY, R1_CAM_BUSY);
  check(BAD_IOVA, R1_CAM_INVALID);
  check(ALIAS, R1_CAM_INVALID);
  check(SHORT, R1_CAM_INVALID);
  check(ACTIVE, R1_CAM_QUARANTINED);
  check(WRONG_ID, R1_CAM_SENSOR);
  check(INIT_FAIL, R1_CAM_SENSOR);
  check(ROUTE_FAIL, R1_CAM_RECEIVER);
  check(START_FAIL, R1_CAM_SENSOR);
  check(DARK, R1_CAM_RECEIVER);
  check(LATCH, R1_CAM_RECEIVER);
  check(WRONG_SIZE, R1_CAM_RECEIVER);
  check(CSI_ERR, R1_CAM_RECEIVER);
  check(MUX_ERR, R1_CAM_RECEIVER);
  check(RESET_FAIL, R1_CAM_RESET);
  check(QUEUE_FAIL, R1_CAM_QUEUE);
  check(IRQ_FAIL, R1_CAM_IRQ);
  check(LATE_IRQ, R1_CAM_IRQ);
  check(NO_FRAME, R1_CAM_TIMEOUT);
  check(STALE, R1_CAM_TIMEOUT);
  check(DROP, R1_CAM_QUEUE);
  check(COALESCE, R1_CAM_OK);
  check(NO_IDLE, R1_CAM_QUARANTINED);
  check(NO_RESET, R1_CAM_QUARANTINED);
  check(NO_STOP, R1_CAM_QUARANTINED);
  check(NO_SYNC, R1_CAM_SYNC);
  check(FINAL_IRQ, R1_CAM_IRQ);
  check(FINAL_CSI, R1_CAM_RECEIVER);
  check(FINAL_MUX, R1_CAM_RECEIVER);
}
#endif
