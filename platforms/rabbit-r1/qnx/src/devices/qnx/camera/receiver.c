#include "receiver.h"

#if !defined(R1_CAMSV_CAPTURE) && !defined(R1_CAMSV_MODEL)
int r1_receiver_prepare(struct r1_receiver *r) { (void)r; return R1_RX_DISABLED; }
int r1_receiver_start(void *r) { (void)r; return R1_RX_DISABLED; }
int r1_receiver_stop(struct r1_receiver *r) { (void)r; return R1_RX_DISABLED; }
#else
#if defined(R1_CAMSV_CAPTURE) && (defined(R1_CAMSV_MODEL) || !defined(__aarch64__))
#error Physical receiver requires AArch64 and excludes the host model
#endif
typedef volatile uint32_t *Regs;
#ifdef R1_CAMSV_MODEL
uint32_t r1_rx_read(Regs, unsigned);
void r1_rx_write(Regs, unsigned, uint32_t);
#define rd r1_rx_read
#define wr r1_rx_write
#else
static uint32_t rd(Regs r, unsigned off) {
  uint32_t v = r[off / 4];
  __asm__ volatile("dsb sy" ::: "memory");
  return v;
}
static void wr(Regs r, unsigned off, uint32_t v) {
  __asm__ volatile("dsb sy" ::: "memory");
  r[off / 4] = v;
  __asm__ volatile("dsb sy" ::: "memory");
}
#endif
static void field(Regs r, unsigned off, uint32_t mask, uint32_t value) {
  wr(r, off, (rd(r, off) & ~mask) | value);
}
enum { NEW, CLOCKED, CONFIGURING, RUNNING, CLOSED, UNSAFE };
enum {
  PORT = 0x24, MUX = 0x2d00, MUX_EXT = MUX + 0x3c,
  IF5 = 0x4200, EXT5 = 0x4204, LANES = 0x4824, CSI = 0x4a00,
  A = 0x4000, B = 0x5000, CAL = 0x48
};
#define EACH_BANK(i) for (unsigned i = A; i <= B; i += 0x1000)

/* Only these analog words are restored by r1metal analog_to_reset.
 * Reject foreign state instead of overwriting a previous owner's values. */
static const struct { unsigned off; uint32_t reset; } retained[] = {
  {0x18, 0x88508850}, {0x1c, 0x8850}, {0x24, 0},
  {0x08, 0x10101010}, {0x0c, 0x1010}, {0, 2}
};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static int analog_idle(Regs a) {
  if (rd(a, 0x40)) return 0;
  EACH_BANK(i) {
    for (unsigned j = 0; j < COUNT(retained); ++j)
      if (rd(a, i + retained[j].off) != retained[j].reset) return 0;
    if (rd(a, i + 0x80) != 2 || rd(a, i + 0xa8) != 7 ||
        rd(a, i + CAL) != 0) return 0;
  }
  return 1;
}
static int idle(Regs t, Regs a) {
  return rd(t, 8) == 0x43210 && rd(t, 0x10) == 0x76543210 &&
         !rd(t, PORT) && !rd(t, IF5) && !rd(t, EXT5) &&
         rd(t, MUX) == 0x06df0080 && !rd(t, MUX_EXT) &&
         rd(t, LANES) == 0xe4000000 && rd(t, CSI) == 0x86160 &&
         analog_idle(a);
}
static int valid(const struct r1_receiver *r) {
  if (!r || !r->delay_us || !r->top || !r->analog ||
      r->top_phys != R1_RX_TOP_PA || r->analog_phys != R1_RX_ANALOG_PA ||
      r->top_bytes < R1_RX_TOP_BYTES || r->analog_bytes < R1_RX_ANALOG_BYTES)
    return 0;
  uintptr_t t = (uintptr_t)r->top, a = (uintptr_t)r->analog;
  return !((t | a) & 3) && t <= UINTPTR_MAX - R1_RX_TOP_BYTES &&
         a <= UINTPTR_MAX - R1_RX_ANALOG_BYTES &&
         (t + R1_RX_TOP_BYTES <= a || a + R1_RX_ANALOG_BYTES <= t);
}
static int trimmed(struct r1_rx_trim trim) {
  return trim.a && trim.b && trim.a != UINT32_MAX && trim.b != UINT32_MAX;
}
int r1_receiver_prepare(struct r1_receiver *r) {
  if (!valid(r)) return R1_RX_ARGUMENT;
  if (r->phase != NEW) return R1_RX_STATE;
  if (!trimmed(r->trim)) return R1_RX_TRIM;
  Regs t = r->top;
  if (rd(t, 0x200) || rd(t, 0x204) || rd(t, 0x614) || !idle(t, r->analog))
    return R1_RX_BUSY;
  r->phase = CLOSED;
  wr(t, 0x614, 0x67);
  field(t, 0x200, 0, 1);
  field(t, 0x204, 0, 0x40);
  if (r->delay_us(r->ctx, 100)) return R1_RX_DELAY;
  if (rd(t, 0x614) != 0x67 || !(rd(t, 0x200) & 1) || !(rd(t, 0x204) & 0x40))
    return R1_RX_VERIFY;
  r->phase = CLOCKED;
  return R1_RX_OK;
}

static void mux_on(Regs t) {
  field(t, MUX, 0, 1u << 31);
  field(t, MUX, 0xf000, 0x8000);
  field(t, MUX_EXT, 3, 1);
  field(t, MUX_EXT, 0x10, 0);
  field(t, MUX, 0, 0x100);
  field(t, MUX, 3u << 28, 2u << 28);
  field(t, MUX, 63u << 22, 27u << 22);
  field(t, MUX, 63u << 16, 31u << 16);
  field(t, MUX, 3u << 9, 0);
  uint32_t v = rd(t, MUX);
  wr(t, MUX, v | 3);
  wr(t, MUX, v & ~3u);
  field(t, MUX_EXT, 0, 0x100);
  field(t, 8, 0xf00, 0x400);
}
static void port(Regs t, unsigned on) {
  field(t, PORT, 1, 0);
  field(t, PORT, 0x700, 0x200);
  field(t, PORT, 1u << 31, on << 31);
  field(t, IF5, 1, on);
  field(t, IF5, 7u << 28, 0);
  field(t, IF5, 0xf000, 0);
  field(t, EXT5, 0x40, on << 6);
  field(t, EXT5, 0x20, 0);
}
static int analog_on(Regs a, struct r1_rx_trim trim) {
  EACH_BANK(i) {
    field(a, i, 0x20, 0);
    field(a, i, 0, 0x40);
    field(a, i, 0x100, 0);
    field(a, i, 0, 0x200);
    field(a, i, 0x800, i == A ? 0x800 : 0);
    field(a, i, 0, 0x1000);
  }
  /* The reference sets B bit zero three times. */
  EACH_BANK(i)
    for (unsigned j = 0; j < 3; ++j)
      field(a, i + 0xa8, 0, i == A ? 1u << j : 1);
  EACH_BANK(i) {
    static const unsigned shift[] = {4, 6, 20, 22, 4, 6};
    for (unsigned j = 0; j < COUNT(shift); ++j)
      field(a, i + (j < 4 ? 0x18 : 0x1c), 3u << shift[j], 1u << shift[j]);
  }
  wr(a, 0x40, 0x90);
  EACH_BANK(i) field(a, i + 0x24, 0xff000000, 0x40000000);
  EACH_BANK(i) field(a, i + 0x80, 3u << 16, 0);
  EACH_BANK(i) {
    static const unsigned shifts[2][3] = {{12, 7, 2}, {27, 22, 20}};
    uint32_t word = i == A ? trim.a : trim.b;
    for (unsigned j = 0; j < 3; ++j) {
      uint32_t value = (word >> shifts[i == B][j]) & 31;
      for (unsigned k = 0; k < 2; ++k) {
        unsigned low = (j % 2) * 16 + k * 8;
        unsigned reg = i + (j == 2 ? 0x0c : 8);
        field(a, reg, 31u << low, value << low);
        if (((rd(a, reg) >> low) & 31) != value) return R1_RX_VERIFY;
      }
    }
  }
  return R1_RX_OK;
}

static int calibrate(struct r1_receiver *r) {
  Regs a = r->analog;
  EACH_BANK(i) field(a, i, 0, 8);
  if (r->delay_us(r->ctx, 30)) return R1_RX_DELAY;
  EACH_BANK(i) field(a, i, 0, 4);
  if (r->delay_us(r->ctx, 1)) return R1_RX_DELAY;
  EACH_BANK(i) {
    field(a, i + 0x18, 0, 1);
    field(a, i + 0x18, 0, 1u << 16);
    field(a, i + 0x1c, 0, 1);
  }
  if (r->delay_us(r->ctx, 1)) return R1_RX_DELAY;
  EACH_BANK(i) {
    for (unsigned n = 0; ; ++n) {
      uint32_t status = rd(a, i + CAL);
      if (status == UINT32_MAX) return R1_RX_VERIFY;
      if (status & 0x38) break;
      if (n == 100) return i == A ? R1_RX_CAL_A : R1_RX_CAL_B;
      if (r->delay_us(r->ctx, 30)) return R1_RX_DELAY;
    }
  }
  return R1_RX_OK;
}

static void csi_on(Regs t) {
  wr(t, CSI + 0x0c, 0);
  wr(t, CSI + 0x08, 0x1500);
  field(t, CSI, 1u << 27, 0);
  field(t, CSI, 0x80, 0);
  field(t, CSI, 0, 0x1001f);
  field(t, CSI, 0, 1u << 25);
  field(t, CSI + 0x40, 0xff, 0x1b);
  field(t, CSI + 0x74, 0x400, 0);
  field(t, CSI + 0x74, 0x800, 0);
  field(t, CSI + 0x74, 7, 3);
  field(t, CSI + 0xe8, 0xff, 0);
  field(t, CSI + 0xe8, 0x700, 0);
  field(t, CSI + 0x120, 0xffff, 0xff00);
  field(t, CSI + 0x120, 0xffff0000, 0x1d0000);
  field(t, CSI + 0x20, 1, 0);
  wr(t, CSI + 0x18, 0x8000001a);
  wr(t, CSI + 0x10, UINT32_MAX);
  wr(t, CSI + 0x14, UINT32_MAX);
  wr(t, CSI + 0x110, 0x1f);
}

int r1_receiver_stop(struct r1_receiver *r) {
  if (!r) return R1_RX_ARGUMENT;
  if (r->phase == UNSAFE) return R1_RX_QUARANTINE;
  if (r->phase == NEW || r->phase == CLOSED) return R1_RX_OK;
  if (r->phase == CLOCKED) { r->phase = CLOSED; return R1_RX_OK; }
  if ((r->phase != RUNNING && r->phase != CONFIGURING) || !valid(r))
    return R1_RX_QUARANTINE;
  Regs t = r->top, a = r->analog;
  r->phase = UNSAFE;
  port(t, 0);
  field(t, CSI, 31, 0);
  EACH_BANK(i) {
    field(a, i, 8, 0);
    field(a, i, 4, 0);
  }
  EACH_BANK(i)
    for (unsigned j = 0; j < COUNT(retained); ++j)
      wr(a, i + retained[j].off, retained[j].reset);
  wr(a, 0x40, 0);
  if ((rd(t, PORT) >> 31) || (rd(t, IF5) & 1) || (rd(t, EXT5) & 0x40) ||
      (rd(t, CSI) & 31) || !analog_idle(a)) return R1_RX_QUARANTINE;
  r->phase = CLOSED;
  return R1_RX_OK;
}

int r1_receiver_start(void *rx) {
  struct r1_receiver *r = rx;
  if (!valid(r)) return R1_RX_ARGUMENT;
  if (r->phase != CLOCKED) return R1_RX_STATE;
  if (!trimmed(r->trim)) return R1_RX_TRIM;
  Regs t = r->top;
  if (!idle(t, r->analog)) return R1_RX_BUSY;
  r->phase = CONFIGURING;
  mux_on(t);
  port(t, 1);
  int result = analog_on(r->analog, r->trim);
  if (result) goto unwind;
  result = calibrate(r);
  if (result) goto unwind;
  static const unsigned lanes[] = {1, 2, 0, 3};
  for (unsigned j = 0; j < COUNT(lanes); ++j) {
    unsigned shift = 24 + 2 * j;
    field(t, LANES, 3u << shift, lanes[j] << shift);
  }
  if (r->delay_us(r->ctx, 30)) {
    result = R1_RX_DELAY;
    goto unwind;
  }
  csi_on(t);
  if (rd(t, PORT) != 0x80000200 || rd(t, IF5) != 1 || rd(t, EXT5) != 0x40 ||
      rd(t, LANES) != 0xc9000000 || rd(t, CSI) != 0x0209617f ||
      rd(t, MUX) != 0xa6df8180 || rd(t, MUX_EXT) != 0x101 ||
      rd(t, 8) != 0x43410 || rd(t, 0x10) != 0x76543210) {
    result = R1_RX_VERIFY;
    goto unwind;
  }
  r->phase = RUNNING;
  return R1_RX_OK;
unwind:
  return r1_receiver_stop(r) ? R1_RX_QUARANTINE : result;
}
#endif
