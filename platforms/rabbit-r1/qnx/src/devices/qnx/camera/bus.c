#include "bus.h"

#if defined(R1_CAM_I2C2) && (!defined(__aarch64__) || defined(R1_CAM_BUS_MODEL) || defined(R1_CAMSV_MODEL))
#error Physical I2C2 requires AArch64 and excludes model builds
#endif

#if defined(R1_CAM_I2C2) || defined(R1_CAM_BUS_MODEL)
/* Rabbit 8167c8c1 i2c-mtk.h V2 offsets, i2c-mtk.c WRRD and PIO.
 * R1 merged.dts selects AP +0x100 and CCU +0x200 on I2C2. */
typedef struct r1_cam_bus Bus;
enum {
  AP = 0x100, CCU = 0x200, DATA = 0, SLAVE = 4, MASK = 8, STATUS = 12,
  CONTROL = 0x10, LENGTH = 0x14, COUNT = 0x18, START = 0x24,
  CLEAR = 0x38, AUX = 0x44, FIFO = 0xf4,
  DONE = 1, RS = 2, DMA = 4, CLOCK_EXT = 8, DIR_CHANGE = 16,
  ACKERR = 32, DMA_ACK = 256, ASYNC = 512, CLEAR_CHANNEL = 5,
  MAX_POLLS = 32768
};

/* I2C0 is a single channel. I2C2 has distinct AP and CCU banks. */
static unsigned channel(Bus *b) {return b->physical==R1_CAM_I2C2_BASE?AP:0;}
static unsigned slave(Bus *b) {return channel(b)?0x40:0xb0;}
#ifdef R1_CAM_BUS_MODEL
uint16_t r1_bus_model_read(void *, unsigned, unsigned);
void r1_bus_model_write(void *, unsigned, unsigned, uint16_t);
static unsigned read_at(Bus *b, unsigned off) {
  return r1_bus_model_read(b->ctx, off, off == channel(b) + DATA ? 1 : 2);
}
static void put(Bus *b, unsigned reg, uint16_t v) {
  r1_bus_model_write(b->ctx, channel(b) + reg, reg == DATA ? 1 : 2, v);
}
#else
static unsigned read_at(Bus *b, unsigned off) {
  volatile uint8_t *p = b->base + off;
  unsigned v = off == channel(b) + DATA ? *p : *(volatile uint16_t *)p;
  __asm__ volatile("dmb osh" ::: "memory");
  return v;
}
static void put(Bus *b, unsigned reg, uint16_t v) {
  volatile uint8_t *p = b->base + channel(b) + reg;
  __asm__ volatile("dmb osh" ::: "memory");
  if (reg == DATA) *p = (uint8_t)v;
  else *(volatile uint16_t *)p = v;
  __asm__ volatile("dsb osh" ::: "memory");
}
#endif

static unsigned get(Bus *b, unsigned reg) { return read_at(b, channel(b) + reg); }

static int idle(Bus *b) {
  if (!channel(b)) return !(get(b, START)&1);
  return !((read_at(b, START) | get(b, START) | read_at(b, CCU + START)) & 1);
}

static int matches(Bus *b, unsigned control, unsigned n) {
  return !get(b, MASK) && get(b, CONTROL) == control &&
         get(b, SLAVE) == slave(b) && get(b, LENGTH) == n &&
         get(b, COUNT) == ((control & DIR_CHANGE) ? 2u : 1u) &&
         (!(control & DIR_CHANGE) || get(b, AUX) == 1);
}

struct budget { uint64_t start, last; unsigned limit; };
static int check(Bus *b, struct budget *t) {
  if (b->ready(b->ctx) != 1) return R1_BUS_UNAVAILABLE;
  uint64_t now = b->now_us(b->ctx);
  if (now == UINT64_MAX || now < t->last || now - t->start >= t->limit)
    return R1_BUS_TIMEOUT;
  t->last = now;
  return R1_BUS_OK;
}

static int transfer(Bus *b, const uint8_t *tx, unsigned n,
                    uint8_t *rx, unsigned timeout) {
  uint64_t start = b->now_us(b->ctx);
  if (start == UINT64_MAX) return R1_BUS_TIMEOUT;
  struct budget t = {start, start, timeout};
  int rc = check(b, &t);
  if (rc) return rc;
  if (!idle(b) || get(b, MASK) || get(b, STATUS) ||
      (get(b, CONTROL) & (DMA | DMA_ACK | ASYNC)) || get(b, FIFO) > 1)
    return R1_BUS_BUSY;

  /* No appm_used on I2C2. Use separate AUX, write address for both
   * operations and exactly one hardware start, including the read. */
  unsigned control = ACKERR | CLOCK_EXT | (rx ? DIR_CHANGE | RS : 0);
  if ((rc = check(b, &t)) != R1_BUS_OK) return rc;
  put(b, CONTROL, control);
  put(b, SLAVE, slave(b));
  put(b, CLEAR, channel(b)?CLEAR_CHANNEL:1);
  put(b, LENGTH, n);
  if (rx) put(b, AUX, 1);
  put(b, COUNT, rx ? 2 : 1);
  if (!matches(b, control, n) || get(b, FIFO) > 1) return R1_BUS_CONFIG;
  for (unsigned i = 0; i < n; ++i) put(b, DATA, tx[i]);
  if (!idle(b) || !matches(b, control, n) || get(b, STATUS))
    return R1_BUS_CONFIG;
  if ((rc = check(b, &t)) != R1_BUS_OK) return rc;
  put(b, START, 1);

  for (unsigned i = 0; i < MAX_POLLS; ++i) {
    if ((rc = check(b, &t)) != R1_BUS_OK) return rc;
    unsigned status = get(b, STATUS);
    if (status & ~DONE) return R1_BUS_ERROR;
    if (!status || (get(b, START) & 1)) continue;
    if (!idle(b) || !matches(b, control, n) || get(b, STATUS) != DONE)
      return R1_BUS_ERROR;

    /* Rabbit consumes exactly AUX bytes after completion. Raw 1 on
     * other R1 V2 ports is not a count. Reject explicit mismatches. */
    uint8_t value = 0;
    if (rx) {
      unsigned fifo = get(b, FIFO);
      if (fifo != 1 && fifo != 0x10 && fifo != 0x11) return R1_BUS_FIFO;
      value = (uint8_t)get(b, DATA);
    }
    if (get(b, FIFO) > 1) return R1_BUS_FIFO;
    if (!idle(b) || get(b, STATUS) != DONE) return R1_BUS_ERROR;
    if ((rc = check(b, &t)) != R1_BUS_OK) return rc;
    put(b, STATUS, DONE); /* W1C only our clean completion */
    if (get(b, STATUS) || !idle(b) || !matches(b, control, n)) return R1_BUS_ERROR;
    if ((rc = check(b, &t)) != R1_BUS_OK) return rc;
    if (rx) *rx = value;
    return R1_BUS_OK;
  }
  return R1_BUS_TIMEOUT;
}
#endif

int r1_cam_i2c2(void *ctx, uint8_t addr7, const uint8_t *tx, unsigned n,
                uint8_t *rx, unsigned timeout_us) {
#if defined(R1_CAM_I2C2) || defined(R1_CAM_BUS_MODEL)
  Bus *b = ctx;
  if (!b || !b->base || ((uintptr_t)b->base & (R1_CAM_I2C2_BYTES - 1)) ||
      b->physical != R1_CAM_I2C2_BASE || b->bytes < R1_CAM_I2C2_BYTES ||
      !b->ready || !b->now_us || addr7 != 0x20 || !tx ||
      n != (rx ? 2u : 4u) || !timeout_us || timeout_us > 10000)
    return R1_BUS_INVALID;
  if (b->retired) return R1_BUS_RETIRED;
  b->retired = 1;
  int rc = transfer(b, tx, n, rx, timeout_us);
  if (rc == R1_BUS_OK) b->retired = 0;
  return rc;
#else
  (void)ctx; (void)addr7; (void)tx; (void)n; (void)rx; (void)timeout_us;
  return R1_BUS_DISABLED;
#endif
}

/* The amplifier has 8-bit register addresses. No arbitrary slave selection. */
int r1_amp_i2c0(struct r1_cam_bus *b,uint8_t reg,uint8_t value,uint8_t *rx) {
#if defined(R1_CAM_I2C2) || defined(R1_CAM_BUS_MODEL)
  if (!b || !b->base || ((uintptr_t)b->base & 4095) ||
      b->physical!=0x11007000 || b->bytes<4096 || !b->ready || !b->now_us ||
      (rx && reg!=0) || (!rx && (!reg || reg==0xfe))) return R1_BUS_INVALID;
  if (b->retired) return R1_BUS_RETIRED;
  b->retired=1;
  uint8_t bytes[]={reg,value};
  int rc=transfer(b,bytes,rx?1:2,rx,10000);
  if(rc==R1_BUS_OK) b->retired=0;
  return rc;
#else
  (void)b;(void)reg;(void)value;(void)rx;
  return R1_BUS_DISABLED;
#endif
}
