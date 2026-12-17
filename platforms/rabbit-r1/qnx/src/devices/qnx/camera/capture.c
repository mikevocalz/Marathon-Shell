#include "capture.h"

#if !defined(R1_CAMSV_CAPTURE) && !defined(R1_CAMSV_MODEL)
enum r1_cam_result r1_capture(const struct r1_cam_owner *o, uint32_t *out,
                              size_t pixels) {
  (void)o;
  (void)out;
  (void)pixels;
  return R1_CAM_DISABLED;
}
#else
#if defined(R1_CAMSV_CAPTURE) && (defined(R1_CAMSV_MODEL) || !defined(__aarch64__))
#error Physical CAMSV requires AArch64 and excludes the host model
#endif

struct setting { uint16_t reg, value; };
#include <hi846-tables.inc>
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
_Static_assert(COUNT(hi846_init) == 379 && COUNT(hi846_preview) == 39,
               "Incomplete HI846 tables");

typedef const struct r1_cam_owner Owner;
typedef volatile uint32_t *Regs;
enum {
  MODULE = 0x10, FORMAT = 0x14, INT_EN = 0x18, SW_CTL = 0x20,
  PUSH = 0x2c, CLOCKS = 0x30, PAK = 0x4c, FBC = 0x110, COUNTS = 0x114,
  ADDRESS = 0x118, SPECIAL = 0x218, XSIZE = 0x230, YSIZE = 0x234,
  STRIDE = 0x238, CON = 0x23c, CON2 = 0x240, CON3 = 0x244, CROP = 0x248,
  DEBUG_SEL = 0x488, MODE = 0x500, VF = 0x504, PXL = 0x508, LIN = 0x50c,
  STATE = 0x53c, HEADER = 0xe00, HEADER_ADDR = 0xe04,
  CSI_STATUS = 0x4a14, MUX_STATUS = 0x2d08, MEASURED = 0x2d14,
  VSYNC = 1, DONE = 0x100000, ERRORS = 0x30030, DOUBLE_BUF = 1u << 30
};
#ifdef R1_CAMSV_MODEL
uint32_t r1_model_read(Regs, unsigned);
void r1_model_write(Regs, unsigned, uint32_t);
#define rd r1_model_read
#define wr r1_model_write
#else
static uint32_t rd(Regs r, unsigned offset) {
  uint32_t value = r[offset / 4];
  __asm__ volatile("dsb sy" ::: "memory");
  return value;
}
static void wr(Regs r, unsigned offset, uint32_t value) {
  __asm__ volatile("dsb sy" ::: "memory");
  r[offset / 4] = value;
  __asm__ volatile("dsb sy" ::: "memory");
}
#endif
static void update(Regs r, unsigned offset, uint32_t clear, uint32_t set) {
  wr(r, offset, (rd(r, offset) & ~clear) | set);
}

static int sensor(Owner *o, uint16_t reg, uint16_t value, uint8_t *rx) {
  uint8_t tx[] = {reg >> 8, reg & 255, value >> 8, value & 255};
  return o->i2c(o->ctx, 0x20, tx, rx ? 2 : 4, rx, 10000);
}
static int program(Owner *o, const struct setting *table, size_t n) {
  for (size_t i = 0; i < n; ++i)
    if (sensor(o, table[i].reg, table[i].value, NULL)) return -1;
  return 0;
}
static int stream(Owner *o, int on) {
  int rc = sensor(o, 0x0a00, on ? 0x0100 : 0, NULL);
  return o->delay_us(o->ctx, 10000) || rc;
}

/* Discard startup latches. Require a newly framed, error-free preview. */
static int receiver_ready(Owner *o, Regs s) {
  for (unsigned pass = 0; pass < 2; ++pass) {
    if (pass) {
      wr(s, CSI_STATUS, UINT32_MAX);
      /* A stuck latch cannot establish a second frame. */
      if ((rd(s, CSI_STATUS) & 0x9044) == 0x9044) return 0;
    }
    for (unsigned i = 0; i <= 400; ++i) {
      uint32_t size = rd(s, MEASURED), status = rd(s, CSI_STATUS);
      uint32_t mux = rd(s, MUX_STATUS);
      if ((status & 0x9044) == 0x9044 && (size & 0xffff)) {
        if (pass) return size == ((1632u << 16) | R1_LINES) &&
                         !(status & 0xb0) && !(mux & 1);
        break;
      }
      if (i == 400 || o->delay_us(o->ctx, 1000)) return 0;
    }
  }
  return 0;
}

static int reset(Owner *o, Regs c) {
  wr(c, SW_CTL, 4);
  wr(c, SW_CTL, 0);
  wr(c, SW_CTL, 1);
  int done = 0;
  for (unsigned i = 0; i < 20; ++i) {
    if (rd(c, SW_CTL) == 3) { done = 1; break; }
    if (o->delay_us(o->ctx, 10)) break;
  }
  wr(c, SW_CTL, 0);
  return done;
}

static void geometry(Regs c) {
  wr(c, XSIZE, R1_PITCH - 1);
  wr(c, YSIZE, R1_LINES - 1);
  wr(c, STRIDE, 0x01030000 | R1_PITCH);
  wr(c, CROP, 0);
  wr(c, CON, 0x80000080);
  wr(c, CON2, 0x20002);
  wr(c, CON3, 0x20002);
}

static int idle(Regs c) { return (rd(c, STATE) & 0x3f00) == 0x100; }
static const unsigned clocks[] = {1, 4, 0x8000};

/* r1metal camsv.rs set_window, arm, queue and clocks_on in that order.
 * INT_STATUS is read-to-clear and belongs exclusively to the IRQ owner. */
static enum r1_cam_result arm(Owner *o, Regs c, uint32_t base) {
  update(c, MODE, 1, 0);
  update(c, MODE, 1 << 18, 0);
  update(c, MODE, 1 << 17, 0);
  wr(c, 0x574, 0);
  update(c, MODE, 0, 1 << 16);
  update(c, VF, 2, 0);
  update(c, MODE, 0, 2);
  update(c, MODE, 1 << 13, 0);
  wr(c, PXL, 1632u << 16);
  wr(c, LIN, R1_LINES << 16);
  if (!reset(o, c)) return R1_CAM_RESET;
  update(c, MODULE, 0, 1);
  update(c, MODULE, 0, DOUBLE_BUF);
  wr(c, FORMAT, 1);
  wr(c, INT_EN, 0x1304b1);
  update(c, MODULE, 0x20, 0);
  update(c, MODULE, 0x3f00, 0);
  update(c, MODULE, 0, 4);
  update(c, MODULE, 8, 0);
  update(c, PAK, 7, 1);
  update(c, PAK, 0x30, 0x10);
  wr(c, HEADER, 0);
  update(c, 0x474, 0x80000000, 0);
  wr(c, DEBUG_SEL, UINT32_MAX);
  update(c, SPECIAL, 0, 0x61000000);
  wr(c, FBC, 0);
  update(c, FBC, 0, 0x10000);
  geometry(c);
  update(c, MODE, 0, 1);
  if (rd(c, VF) & 1) return R1_CAM_QUEUE;
  update(c, FBC, 0xff000000, 0);
  update(c, FBC, 0, 0x8000);
  update(c, FBC, 0, 0x400000);
  update(c, MODULE, 0, 0x10);
  update(c, HEADER, 0, 1);
  for (unsigned i = 0; i < R1_CAM_SLOTS; ++i) {
    geometry(c);
    if (!(rd(c, FBC) & 0x8000)) return R1_CAM_QUEUE;
    wr(c, ADDRESS, base + i * R1_CAM_SLOT);
    wr(c, HEADER_ADDR, base + R1_CAM_SLOTS * R1_CAM_SLOT);
    update(c, PUSH, 0, 1);
  }
  for (unsigned i = 0; i < COUNT(clocks); ++i)
    update(c, CLOCKS, 0, clocks[i]);
  uint32_t counts = rd(c, COUNTS);
  if (!(rd(c, MODE) & 1) || (counts & 0xff00007f) != R1_CAM_SLOTS)
    return R1_CAM_QUEUE;
  return R1_CAM_OK;
}

static enum r1_cam_result burst(Owner *o, Regs c) {
  uint32_t bits = 0;
  if (o->irq(o->ctx, 0, 0, &bits) || (bits & ERRORS)) return R1_CAM_IRQ;
  update(c, VF, 0, 1);
  if (!(rd(c, VF) & 1)) return R1_CAM_QUEUE;
  unsigned pending = R1_CAM_SLOTS;
  for (unsigned i = 0; i < 5; ++i) {
    bits = 0;
    int rc = o->irq(o->ctx, DONE, 400, &bits);
    if (rc > 0) return R1_CAM_TIMEOUT;
    if (rc || !(bits & DONE) || (bits & ERRORS)) return R1_CAM_IRQ;
    uint32_t v = rd(c, COUNTS);
    if ((v >> 24) || (v & 127) > pending) return R1_CAM_QUEUE;
    pending = v & 127;
    if (!pending) return R1_CAM_OK;
  }
  return R1_CAM_TIMEOUT;
}

/* Do not tear down a DMA mapping, reset or gate clocks under a live TG. */
static int stop(Owner *o, Regs c, enum r1_cam_result *result) {
  if (rd(c, VF) & 1) {
    update(c, VF, 1, 0);
    for (unsigned i = 0; i < 10; ++i) {
      uint32_t bits = 0;
      int rc = o->irq(o->ctx, VSYNC, 400, &bits);
      if (rc || !(bits & VSYNC)) return 0;
      if (bits & ERRORS) *result = R1_CAM_IRQ;
      if (idle(c)) break;
    }
  }
  if (!idle(c) || (rd(c, VF) & 1)) return 0;
  wr(c, INT_EN, 0);
  /* Preserve read-to-clear status before reset can discard a late error. */
  if (*result == R1_CAM_OK && o->irq_fence(o->ctx)) *result = R1_CAM_IRQ;
  update(c, MODULE, DOUBLE_BUF, 0);
  wr(c, MODULE, 0);
  wr(c, FORMAT, 0);
  wr(c, FBC, 0);
  update(c, MODULE, 0, DOUBLE_BUF);
  if (!reset(o, c)) return 0;
  for (unsigned i = 0; i < COUNT(clocks); ++i)
    update(c, CLOCKS, clocks[i], 0);
  wr(c, FBC, 0);
  update(c, MODULE, 0x10, 0);
  update(c, HEADER, 1, 0);
  update(c, MODE, 1, 0);
  return 1;
}

static int overlaps(uintptr_t a, size_t na, uintptr_t b, size_t nb) {
  return a <= b ? b - a < na : a - b < nb;
}
static int valid(const struct r1_cam_memory *m, uint32_t *out) {
  uintptr_t p[] = {(uintptr_t)m->camsv, (uintptr_t)m->seninf,
                   (uintptr_t)m->cpu, (uintptr_t)out};
  size_t n[] = {4096, 32768, R1_CAM_DMA, R1_WIDTH * R1_HEIGHT * sizeof(*out)};
  for (unsigned i = 0; i < COUNT(p); ++i) {
    if (!p[i] || (p[i] & 3) || p[i] > UINTPTR_MAX - (n[i] - 1)) return 0;
    for (unsigned j = 0; j < i; ++j)
      if (overlaps(p[i], n[i], p[j], n[j])) return 0;
  }
  return m->bytes >= R1_CAM_DMA && m->iova && !(m->iova & 4095) &&
         m->iova <= UINT32_MAX - (R1_CAM_DMA - 1);
}

enum r1_cam_result r1_capture(Owner *o, uint32_t *out, size_t pixels) {
  if (!o || !o->claim || !o->finish || !o->receiver || !o->i2c ||
      !o->delay_us || !o->irq || !o->irq_fence || !o->sync_cpu || !out ||
      pixels < R1_WIDTH * R1_HEIGHT) return R1_CAM_INVALID;
  struct r1_cam_memory m = {0};
  if (o->claim(o->ctx, &m)) return R1_CAM_BUSY;
  enum r1_cam_result result = R1_CAM_INVALID;
  int quarantine = 0;
  Regs c = m.camsv;
  if (!valid(&m, out)) goto finish;
  if (!idle(c) || rd(c, MODULE) != DOUBLE_BUF || rd(c, INT_EN) ||
      rd(c, VF) || rd(c, MODE) || rd(c, FBC) || rd(c, COUNTS) ||
      rd(c, SW_CTL) != 2 || rd(c, 0x510)) {
    result = R1_CAM_BUSY;
    quarantine = 1;
    goto finish;
  }
  uint8_t hi, lo;
  result = R1_CAM_SENSOR;
  if (sensor(o, 0xf17, 0, &hi) || sensor(o, 0xf16, 0, &lo) ||
      hi != 8 || lo != 0x46) goto finish;
  if (program(o, hi846_init, COUNT(hi846_init)) || stream(o, 0)) goto standby;
  if (o->receiver(o->ctx)) {
    result = R1_CAM_RECEIVER;
    goto standby;
  }
  if (program(o, hi846_preview, COUNT(hi846_preview)) || stream(o, 1))
    goto standby;
  if (!receiver_ready(o, m.seninf)) {
    result = R1_CAM_RECEIVER;
    goto standby;
  }
  result = arm(o, c, (uint32_t)m.iova);
  if (result == R1_CAM_OK) result = burst(o, c);
  if (!stop(o, c, &result)) quarantine = 1;
  if (!quarantine && result == R1_CAM_OK &&
      ((rd(m.seninf, CSI_STATUS) & 0xb0) || (rd(m.seninf, MUX_STATUS) & 1) ||
       rd(m.seninf, MEASURED) != ((1632u << 16) | R1_LINES)))
    result = R1_CAM_RECEIVER;
standby:
  if (stream(o, 0)) quarantine = 1;
  if (!quarantine && result == R1_CAM_OK) {
    const uint8_t *last = m.cpu + (R1_CAM_SLOTS - 1) * R1_CAM_SLOT;
    if (o->sync_cpu(o->ctx) ||
        !r1_preview(last, R1_CAM_SLOT, R1_PITCH, out, pixels))
      result = R1_CAM_SYNC;
  }
finish:
  o->finish(o->ctx, quarantine);
  return quarantine ? R1_CAM_QUARANTINED : result;
}
#endif
