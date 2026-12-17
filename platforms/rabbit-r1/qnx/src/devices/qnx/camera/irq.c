#include "irq.h"
#include "capture.h"

#if defined(R1_CAMSV_IRQ) && (defined(R1_CAMSV_IRQ_MODEL) || !defined(__QNXNTO__) || !defined(__aarch64__))
#error R1_CAMSV_IRQ requires QNX AArch64 and excludes the model
#endif

#if !defined(R1_CAMSV_IRQ) && !defined(R1_CAMSV_IRQ_MODEL)
int r1_irq_open(struct r1_cam_irq *q, const struct r1_irq_route *r) {
  (void)q; (void)r;
  return -1;
}
int r1_irq_wait(void *ctx, uint32_t mask, unsigned ms, uint32_t *bits) {
  (void)ctx; (void)mask; (void)ms;
  if (bits) *bits = 0;
  return -1;
}
int r1_irq_before_reset(struct r1_cam_irq *q) { (void)q; return -1; }
int r1_irq_fence(struct r1_cam_irq *q) { (void)q; return -1; }
int r1_irq_close(struct r1_cam_irq *q) { (void)q; return 0; }
#else
#include <errno.h>
enum { INT_EN = 0x18, STATUS = 0x1c, VF = 0x504, ENABLED = 0x1304b1,
       POL = (R1_IRQ_SPI / 32) * 4, CFG = 0xc00 + (R1_IRQ_INTID / 16) * 4,
       MAX_WAKES = 256 };

#ifdef R1_CAMSV_IRQ_MODEL
uint32_t r1_irq_read(volatile const uint32_t *, unsigned);
int r1_irq_attach(unsigned);
int r1_irq_detach(int);
int r1_irq_block(int, uint64_t);
uint64_t r1_irq_now(void);
#else
#include <sys/neutrino.h>
#include <time.h>
static uint32_t r1_irq_read(volatile const uint32_t *base, unsigned offset) {
  uint32_t word = base[offset / 4];
  __asm__ volatile("dsb sy" ::: "memory");
  return word;
}
static int r1_irq_attach(unsigned vector) {
  return InterruptAttachThread(vector, _NTO_INTR_FLAGS_EXCLUSIVE |
                                       _NTO_INTR_FLAGS_NO_UNMASK);
}
static int r1_irq_detach(int id) { return InterruptDetach(id); }
static uint64_t r1_irq_now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) return UINT64_MAX;
  return (uint64_t)t.tv_sec * 1000000000u + t.tv_nsec;
}
static int r1_irq_block(int masked, uint64_t deadline) {
  int flags = masked ? _NTO_INTR_WAIT_FLAGS_UNMASK : 0;
  /* The timeout belongs to the very next kernel call. No FAST wait. */
  if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_INTR | TIMER_ABSTIME,
                   NULL, &deadline, NULL) < 0) return -1;
  return InterruptWait(flags, NULL) < 0 ? errno : 0;
}
#endif

static _Thread_local struct r1_cam_irq *ist;

static int mapped(volatile const uint32_t *p, size_t bytes, size_t need) {
  return p && !((uintptr_t)p & 3) && bytes >= need;
}
int r1_irq_open(struct r1_cam_irq *q, const struct r1_irq_route *r) {
  if (ist || !q || q->regs || !r || r->vector != R1_IRQ_INTID ||
      r->camsv_phys != R1_CAMSV0 ||
      !mapped(r->camsv, r->camsv_bytes, R1_CAM_PAGE) ||
      !mapped(r->sysirq, r->sysirq_bytes, POL + 4) ||
      !mapped(r->gicd, r->gicd_bytes, CFG + 4) ||
      r1_irq_verify_fdt(r->tree, r->tree_bytes)) return -1;
  /* DT level-low SPI through MTK polarity inversion to level-high GIC.
   * Never alter polarity, trigger, routing or another owner's enables. */
  uint32_t pol = r1_irq_read(r->sysirq, POL);
  uint32_t cfg = r1_irq_read(r->gicd, CFG);
  if (pol == UINT32_MAX || !(pol & (1u << (R1_IRQ_SPI % 32))) ||
      (cfg & (2u << ((R1_IRQ_INTID % 16) * 2))) ||
      r1_irq_read(r->camsv, INT_EN) || r1_irq_read(r->camsv, VF)) return -1;
  int id = r1_irq_attach(r->vector);
  if (id < 0) return -1;
  ist = q;
  *q = (struct r1_cam_irq){.regs = r->camsv, .id = id, .masked = 1};
  return 0;
}

static int fail(struct r1_cam_irq *q) {
  q->failed = 1;
  return -1;
}

static int expired(struct r1_cam_irq *q, uint32_t *bits) {
  q->timed_out = 1;
  *bits = q->errors;
  return 1;
}

/* Sole consumer of the read-to-clear word. Keep errors across all waits,
 * including a successful shutdown VSYNC and the final cache fence. */
static uint32_t collect(struct r1_cam_irq *q) {
  uint32_t word = r1_irq_read(q->regs, STATUS);
  q->errors |= word & R1_IRQ_ERRORS;
  if (word == UINT32_MAX) q->failed = 1;
  return word;
}

int r1_irq_wait(void *ctx, uint32_t mask, unsigned ms, uint32_t *bits) {
  struct r1_cam_irq *q = ctx;
  if (!bits) return -1;
  *bits = 0;
  if (!q || ist != q || !q->regs || q->failed || q->checked || q->sealed) return -1;
  if (!mask) {
    if (ms || q->armed || r1_irq_read(q->regs, VF) ||
        r1_irq_read(q->regs, INT_EN) != ENABLED) return fail(q);
    *bits = collect(q) & R1_IRQ_ERRORS;
    q->armed = 1;
    return q->failed ? -1 : 0;
  }
  if (!q->armed || (mask != R1_IRQ_DONE && mask != R1_IRQ_VSYNC) ||
      !ms || ms > R1_IRQ_MAX_MS) return fail(q);
  uint64_t start = r1_irq_now(), span = (uint64_t)ms * 1000000;
  if (start >= UINT64_MAX - span) return fail(q);
  uint64_t deadline = start + span, last = start;
  if (r1_irq_read(q->regs, INT_EN) != ENABLED) return fail(q);
  /* A VSYNC latched before VF was cleared cannot prove shutdown.
   * Preserve any errors. Do not discard DONEs between burst waits. */
  uint32_t vf = r1_irq_read(q->regs, VF);
  if (vf == UINT32_MAX || (vf & 1) != (mask == R1_IRQ_DONE)) return fail(q);
  if (mask == R1_IRQ_DONE && (q->stopped || q->timed_out)) return fail(q);
  if (mask == R1_IRQ_VSYNC) {
    q->stopped = 0;
    collect(q);
    if (q->failed) return -1;
  }
  *bits = q->errors;
  for (unsigned n = 0; n < MAX_WAKES; ++n) {
    uint64_t now = r1_irq_now();
    if (now == UINT64_MAX || now < last) return fail(q);
    if (now >= deadline) return expired(q, bits);
    int rc = r1_irq_block(q->masked, deadline);
    /* Delivery masks the vector. A signal or timeout does not consume
     * an interrupt, so wait again without a second unmask. */
    q->masked = rc == 0;
    if (rc == ETIMEDOUT) return expired(q, bits);
    if (rc == EINTR) { last = now; continue; }
    if (rc) return fail(q);
    uint32_t word = collect(q);
    *bits |= word;
    last = r1_irq_now();
    if (q->failed || last == UINT64_MAX || last < now) return fail(q);
    if (last >= deadline) return expired(q, bits);
    if (word & mask) {
      if (mask == R1_IRQ_DONE) q->done = 1;
      else q->stopped = 1;
      return 0;
    }
    if (word & R1_IRQ_ERRORS) return 0;
  }
  return fail(q);
}

static int sample_off(struct r1_cam_irq *q) {
  if (!q || ist != q || !q->regs || !q->armed || q->failed || q->sealed) return -1;
  if (r1_irq_read(q->regs, INT_EN) || (r1_irq_read(q->regs, VF) & 1))
    return fail(q);
  collect(q);
  return q->failed || q->timed_out || q->errors || !q->done || !q->stopped ? -1 : 0;
}

int r1_irq_before_reset(struct r1_cam_irq *q) {
  if (!q || ist != q || q->checked || sample_off(q)) return -1;
  q->checked = 1;
  return 0;
}

int r1_irq_fence(struct r1_cam_irq *q) {
  if (sample_off(q) || !q->checked) return -1;
  q->sealed = 1;
  return 0;
}

int r1_irq_close(struct r1_cam_irq *q) {
  if (!q) return -1;
  if (!q->regs) return 0;
  if (ist != q) return -1;
  if (r1_irq_read(q->regs, INT_EN) || (r1_irq_read(q->regs, VF) & 1))
    return fail(q);
  if (r1_irq_detach(q->id) != 0) return fail(q);
  ist = NULL;
  *q = (struct r1_cam_irq){0};
  return 0;
}
#endif
