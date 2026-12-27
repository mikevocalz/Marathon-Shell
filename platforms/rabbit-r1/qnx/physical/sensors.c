#include "sensors.h"

#if defined(R1_PHYSICAL) && defined(R1_SENSOR_TEST)
#error Select a single R1 sensor backend
#endif

#if defined(R1_PHYSICAL) || defined(R1_SENSOR_TEST)
/* Rabbit MT6765 kernel 8167c8c, i2c-mtk.h V2_OFFSET_* and i2c-mtk.c
 * transfer path. Both default channels are +0x100 in the merged R1 tree.
 * The polling process owns the mappings until exit. No DMA or IRQ setup. */
enum {
  APMIXED = 0x1000c000, TOP = 0x10000000, INFRA = 0x10001000,
  GPIO = 0x10005000, I2C4 = 0x11011000, I2C6 = 0x1100d000,
  DIN = 0x200, CHANNEL = 0x100, DATA = 0, SLAVE = 4, MASK = 8,
  STATUS = 0x0c, CONTROL = 0x10, LENGTH = 0x14, COUNT = 0x18,
  DELAY = 0x1c, EXT_CONF = 0x28, DIVIDER = 0x48, HW_TIMEOUT = 0x4c,
  TIMING = 0x20, START = 0x24, LTIMING = 0x2c, HS = 0x30,
  IO_CONFIG = 0x34, FIFO_CLEAR = 0x38, AUX = 0x44, FIFO_STAT = 0xf4,
  TRANSAC_START = 1, DONE = 1, INTR_ALL = 0x1ff, RESTART = 2, DMA = 4, CLOCK_EXT = 8,
  CHANGE_DIR = 16, DETECT_NACK = 32, FIFO_CLEAR_CHANNEL = 5,
  POLL_LIMIT = 32768, TIMEOUT_US = 3000
};

struct port {
  uint32_t base;
  volatile uint8_t *map;
  int stopped, configured, owned, timeout_zero;
  unsigned source;
  struct r1_sensor_status status;
  struct r1_setup setup;
};

static struct sensor_state {
  struct port gpio, panel, wheel, top, infra, pll;
  struct r1_wheel angle;
  struct r1_column_stats column;
  struct r1_observation observed;
  uint64_t wheel_ms;
#ifdef R1_WHEEL_STARTUP
  enum { CHECK_PIN, RELEASE_PIN, IDENTIFY, CHECK_ID, READ_MODE, STANDBY, CONTINUOUS, VERIFY_MODE, RUN } phase;
  uint8_t mode, wia, initial_latch;
#endif
  int sampled, armed, wheel_pending;
  unsigned edges;
} state;

#ifdef R1_PHYSICAL
#if !defined(__QNXNTO__) || !defined(__aarch64__)
#error R1_PHYSICAL requires QNX ARM64
#endif
#include <sys/mman.h>
#include <time.h>

static uint64_t now_us(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t))
    return UINT64_MAX;
  return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
static int ready(struct port *p, uint32_t base) {
  if (p->stopped)
    return 0;
  if (!p->map) {
    int prot = PROT_NOCACHE | PROT_READ;
    if (base == I2C4 || base == I2C6)
      prot |= PROT_WRITE;
    void *m = mmap_device_memory(NULL, 4096, prot, 0, base);
    if (!m || m == MAP_FAILED) {
      p->stopped = 1;
      return 0;
    }
    p->map = m;
    p->base = base;
  }
  return 1;
}
static uint32_t load(struct port *p, unsigned offset) {
  volatile uint8_t *addr = p->map + offset;
  uint32_t v;
  if (p->base == APMIXED || p->base == GPIO || p->base == TOP || p->base == INFRA)
    v = *(volatile uint32_t *)addr;
  else if (offset == CHANNEL + DATA)
    v = *addr;
  else
    v = *(volatile uint16_t *)addr;
  __asm__ volatile("dmb osh" ::: "memory");
  return v;
}
static void store(struct port *p, unsigned offset, uint16_t v) {
  volatile uint8_t *addr = p->map + offset;
  __asm__ volatile("dmb osh" ::: "memory");
  if (offset == CHANNEL + DATA)
    *addr = (uint8_t)v;
  else
    *(volatile uint16_t *)addr = v;
  __asm__ volatile("dsb osh" ::: "memory");
}
#else
#define now_us r1_test_us
static int ready(struct port *p, uint32_t base) {
  p->base = base;
  return !p->stopped;
}
static uint32_t load(struct port *p, unsigned offset) {
  return r1_test_read(p->base, offset);
}
static void store(struct port *p, unsigned offset, uint16_t v) {
  r1_test_write(p->base, offset, v);
}
void r1_test_reset(void) {
  state = (struct sensor_state){0};
#ifdef R1_WHEEL_STARTUP
  state.phase = RUN;
#endif
}
#ifdef R1_WHEEL_STARTUP
void r1_test_cold_start(void) { state = (struct sensor_state){0}; }
#endif
#endif

static unsigned reg(struct port *p, unsigned offset) {
  return load(p, CHANNEL + offset);
}
static void put(struct port *p, unsigned offset, unsigned v) {
  store(p, CHANNEL + offset, (uint16_t)v);
}
/* Legacy count check for idle, residual and explicit size mismatches.
 * The V2 field is unverified. See the completed panel read below. */
static unsigned depth(struct port *p) {
  return (reg(p, FIFO_STAT) >> 4) & 15;
}

static int fault(struct port *p, const char *reason, unsigned value) {
  p->status.reason = reason;
  p->status.value = value;
  return 0;
}

/* CLK_CFG_6 and INFRA gate status from Rabbit clk-mt6765.c. Gate bits
 * are active high. Only observe clocks, never enable or switch them. */
static int clock_path(struct port *p, unsigned *parent) {
  if (!ready(&state.top, TOP) || !ready(&state.infra, INFRA))
    return fault(p, "clock map", 0);
  unsigned mux = load(&state.top, 0xa0) & 0x87;
  if (mux & 0x80)
    return fault(p, "mux off", mux);
  if (mux > 4 || (p->configured && mux != p->source))
    return fault(p, "parent", mux);
  if (load(&state.infra, 0x90) & (1u << 11))
    return fault(p, "AP off", 0);
  int panel = p == &state.panel;
  if (load(&state.infra, panel ? 0xac : 0xc8) & (panel ? 128 : 64))
    return fault(p, "gate", panel ? 4 : 6);
  *parent = mux;
  return 1;
}

/* Rabbit clk-mt6765.c and clk-pll.c. UNIV2PLL uses 22 PCW bits,
 * 8 integer bits and postdivider at bit 24. Accept only 26 MHz * 96
 * with no postdivision. Parent 2 divides this by 2, 5 and 2 again.
 * Observe the PLL, never write the clock tree. */
static int check_pll(struct port *p) {
  if (!ready(&state.pll, APMIXED))
    return fault(p, "PLL map", 0);
  unsigned enabled = load(&state.pll, 0x26c);
  unsigned pcw = load(&state.pll, 0x270) & 0x073fffff;
  unsigned power = load(&state.pll, 0x278) & 3;
  if ((enabled & 0x800001) != 0x800001 || enabled == UINT32_MAX || power != 1)
    return fault(p, "power", (power << 2) | ((enabled >> 22) & 2) | (enabled & 1));
  if (pcw != (96u << 14))
    return fault(p, "PLL", pcw);
  return 1;
}

/* The two idle channels differ in which divider fields are implemented.
 * Preserve the open-drain pad settings. The reset signature is specific
 * to the 17:57 R1 observation, not a general license to retime a bus. */
static int init_channel(struct port *p, unsigned parent, int apply) {
  int pll = parent == 2;
  unsigned reset_div = p == &state.panel ? 0x1f1f : 0x1f;
  if ((parent && !pll) || reg(p, TIMING) || reg(p, LTIMING) ||
      (pll ? (reg(p, IO_CONFIG) != 0x93 || reg(p, DIVIDER) != reset_div)
           : (reg(p, IO_CONFIG) & ~3u)))
    return fault(p, "timing", parent);
  if (pll && !check_pll(p)) return 0;
  unsigned hs = reg(p, HS);
  if (hs)
    return fault(p, "speed", hs);
  /* MTK V2, clock-div 5, 400 kHz, 45% high. At 24.96 MHz the
   * high calculation crosses 400 kHz, limiting step to 8. Use
   * sample 5 x step 6, low sample 1 x step 35. Timeout in low
   * periods is ceil(24960 * 2 / 36). Keep the 26 MHz path. */
  const uint16_t setup[][2] = {
      {DIVIDER, 0x0404}, {HW_TIMEOUT, pll ? 1387 : 1156},
      {EXT_CONF, 0x1801}, {DELAY, 10}, {pll ? HS : IO_CONFIG, pll ? 0 : 3},
      {LTIMING, pll ? 35 : 8}, {TIMING, pll ? 0x405 : 7}};
  for (unsigned i = 0; i < sizeof setup / sizeof *setup; ++i) {
    unsigned offset = setup[i][0], old = reg(p, offset);
    if (pll && offset == DIVIDER && old == reset_div) continue;
    if (old && old != setup[i][1])
      return fault(p, "partial", (offset << 16) | old);
  }
  if (!apply) return 1;
  p->stopped = 1;
  p->configured = 1;
  p->source = parent;
  unsigned current;
  if (!clock_path(p, &current)) return 0;
  for (unsigned i = 0; i < sizeof setup / sizeof *setup; ++i) {
    unsigned offset = setup[i][0], value = setup[i][1];
    put(p, offset, value);
    unsigned actual = reg(p, offset);
    /* Rabbit writes the V2 timeout without assuming readable storage.
     * Both R1 channels returned zero here. Only a local write from
     * the observed reset state may establish this exception. */
    if (pll && offset == HW_TIMEOUT && !actual && !p->setup.timeout &&
        !p->setup.ext && !p->setup.delay) {
      p->timeout_zero = 1;
      continue;
    }
    if (actual != value && !(pll && offset == DIVIDER &&
                            p == &state.wheel && actual == 4))
      return fault(p, "cfg", (offset << 16) | actual);
  }
  /* Stay stopped until the first complete, acknowledged transfer. */
  return 1;
}

static int channels_idle(struct port *p) {
  /* Rabbit i2c-mtk.c mt_i2c_wait_done masks I2C_TRANSAC_START
   * on every read. Other START bits are not a busy indication. */
  static const char *const channels[] = {"base", "AP", "CCU"};
  unsigned v;
  for (unsigned i = 0; i < 3; ++i) {
    v = load(p, i * CHANNEL + START);
    if (v & TRANSAC_START)
      return fault(p, channels[i], v);
  }
  return 1;
}

/* merged DT och1970@0d reset-gpio 173. Read bank 5 bit 13
 * and mux field 5 through the read-only observation mapping. */
static void observe_reset_pin(void) {
  if (!ready(&state.gpio, GPIO)) return;
  struct r1_observation *o = &state.observed;
  o->mode = (load(&state.gpio, 0x450) >> 20) & 15;
  o->output = (load(&state.gpio, 0x50) >> 13) & 1;
  o->latch = (load(&state.gpio, 0x150) >> 13) & 1;
  o->level = (load(&state.gpio, 0x250) >> 13) & 1;
  o->sampled = 1;
}

#ifdef R1_WHEEL_STARTUP
/* R1 merged DT, och1970@0d. Only release an already driven reset.
 * Never reconfigure the pin, pull a running sensor low, or switch rails. */
static int wheel_pin(int release) {
  struct port *p = &state.wheel;
  struct r1_observation *o = &state.observed;
  observe_reset_pin();
  if (!o->sampled || o->mode || !o->output)
    return fault(p, "GPIO173", o->mode);
  unsigned mux = (load(&state.gpio, 0x440) >> 4) & 0xff;
  if (mux != 0x11) return fault(p, "mux6", mux);
  if (state.phase == CHECK_PIN) state.initial_latch = o->latch;
  if (o->latch != o->level) return fault(p, "level", o->level);
  if (release && state.initial_latch != o->latch) return fault(p, "owner", o->latch);
  if (o->latch || !release) return 1;
#ifdef R1_PHYSICAL
  volatile uint32_t *gpio = mmap_device_memory(NULL, 4096,
      PROT_READ | PROT_WRITE | PROT_NOCACHE, 0, GPIO);
  if (!gpio || gpio == MAP_FAILED) return fault(p, "pin map", 0);
  gpio[0x154 / 4] = 1u << 13; /* GPIO_DOUT5_SET */
  __asm__ volatile("dsb osh" ::: "memory");
  munmap_device_memory((void *)gpio, 4096);
#else
  r1_test_write(GPIO, 0x154, 1u << 13);
#endif
  observe_reset_pin();
  return o->latch || fault(p, "latch", 0);
}
#endif

/* Only an owned, completed OCH1970 XYZ read may be retired late.
 * Do not reset either controller or acknowledge any other transaction. */
static int completed_xyz(struct port *p) {
  return p == &state.wheel && p->owned && channels_idle(p) &&
         reg(p, MASK) == 0 && reg(p, SLAVE) == (0x0d << 1) &&
         reg(p, CONTROL) == (CLOCK_EXT | DETECT_NACK | RESTART | CHANGE_DIR) &&
         reg(p, LENGTH) == 1 && reg(p, AUX) == 8 && reg(p, COUNT) == 2 &&
         (reg(p, STATUS) & INTR_ALL) == DONE;
}

/* Fixed CST328 report messages and OCH1970 combined register reads.
 * The optional startup path may write only CNTL2 at the wheel address. */
enum operation { FIRST, SECOND, READ_FIRST, READ_SECOND, READ_KEYS, ACK, XYZ,
                 PIN, WIA, MODE, SET_MODE };
static int transfer(enum operation op, uint8_t *out) {
  static const struct {
    uint8_t tx[3], send, receive;
    char stage;
  } commands[] = {
      [FIRST] = {{0xd0, 0}, 2, 0, 'P'},
      [SECOND] = {{0xd0, 7}, 2, 0, 'P'},
      [READ_FIRST] = {{0}, 0, 7, 'R'},
      [READ_SECOND] = {{0}, 0, 6, 'R'},
      [READ_KEYS] = {{0}, 0, 8, 'R'},
      [ACK] = {{0xd0, 0, 0xab}, 3, 0, 'A'},
      [XYZ] = {{0x17}, 1, 8, 'W'},
#ifdef R1_WHEEL_STARTUP
      [PIN] = {{0}, 0, 0, 'G'},
      [WIA] = {{0}, 1, 1, 'I'},
      [MODE] = {{0x21}, 1, 1, 'M'},
      [SET_MODE] = {{0x21}, 2, 0, 'C'},
#endif
  };
  int wheel = op >= XYZ;
  struct port *p = wheel ? &state.wheel : &state.panel;
  if (p->stopped)
    return 0;
  p->status.stage = commands[op].stage;
  unsigned parent;
  if (!clock_path(p, &parent))
    return 0;
  if (!ready(p, wheel ? I2C6 : I2C4))
    return fault(p, "map", 0);
  unsigned tx = commands[op].send, rx = commands[op].receive;
  unsigned slave = ((wheel ? 0x0d : 0x1a) << 1) | !tx;
  unsigned control = CLOCK_EXT | DETECT_NACK;
  unsigned count = tx && rx ? 2 : 1;
  unsigned length = tx ? tx : rx;
  if (count == 2)
    control |= RESTART | CHANGE_DIR;

  /* Do not clear someone else's interrupt, queue or FIFO. An uncertain
   * in-flight transaction retires just this bus and preserves its fault. */
  unsigned v;
  if (!channels_idle(p)) return 0;
  /* The R1 hands off 0x1ff on both AP channels. INTR_MASK enables
   * delivery, INTR_STAT holds pending events. Never accept partial
   * enables, reserved bits, or a changed mask after taking ownership. */
  unsigned mask = reg(p, MASK);
  if (mask && (mask != INTR_ALL || p->owned))
    return fault(p, "mask", mask);
  if ((v = reg(p, STATUS) & INTR_ALL))
    return fault(p, "pending", v);
  if ((v = reg(p, CONTROL)) & DMA)
    return fault(p, "DMA", v);
  if (depth(p))
    return fault(p, "FIFO", reg(p, FIFO_STAT));
  p->setup = (struct r1_setup){parent, reg(p, TIMING), reg(p, LTIMING),
                               reg(p, DIVIDER), reg(p, IO_CONFIG), 1,
                               reg(p, HS), reg(p, HW_TIMEOUT),
                               reg(p, EXT_CONF), reg(p, DELAY)};
  uint64_t start = now_us();
  if (start == UINT64_MAX)
    return fault(p, "clock", 0);

  if (parent == 2 && !check_pll(p)) return 0;
  if (parent == 2 && (p->configured || p->setup.high || p->setup.low)) {
    if (p->setup.timeout == 1387) p->timeout_zero = 0;
    else if (!p->timeout_zero || !p->owned || p->setup.timeout)
      return fault(p, "changed", p->setup.timeout);
    if (p->setup.ext != 0x1801 || p->setup.delay != 10 ||
        p->setup.high != 0x405 || p->setup.low != 35 || p->setup.pins != 0x93 ||
        (p->setup.divider != 0x404 && !(p == &state.wheel && p->setup.divider == 4)))
      return fault(p, "changed", p->setup.divider);
  }
  int init = !p->owned && !p->setup.high && !p->setup.low && (op == FIRST || op == XYZ || op == WIA || op == PIN);
  if (init) {
    if (!init_channel(p, parent, 0)) return 0;
  } else {
    if (!p->setup.high)
      return fault(p, "timing", load(p, TIMING));
    if (!p->setup.low)
      return fault(p, "low", load(p, LTIMING));
    if ((v = reg(p, HS)))
      return fault(p, "speed", v);
    if ((p->setup.pins & 3) != 3)
      return fault(p, "pins", p->setup.pins);
  }
#ifdef R1_WHEEL_STARTUP
  if (wheel && op != XYZ) {
    if (parent != 2) return fault(p, "parent", parent);
    if (!wheel_pin(op == PIN && state.phase == RELEASE_PIN)) return 0;
    if (op == PIN) return 1;
    if (!state.observed.latch) return fault(p, "reset", 0);
  }
#endif
  /* Keep delivery disabled throughout our exclusive polling session.
   * Do not acknowledge old status, change MCU routing or touch CCU. */
  p->stopped = 1;
  if (mask) {
    if (!channels_idle(p)) return 0;
    if (reg(p, MASK) != mask || (reg(p, STATUS) & INTR_ALL) ||
        (reg(p, CONTROL) & DMA) || depth(p))
      return fault(p, "changed", mask);
    put(p, MASK, 0);
    if ((v = reg(p, MASK)))
      return fault(p, "enable", v);
    if ((v = reg(p, STATUS) & INTR_ALL))
      return fault(p, "pending", v);
  }
  if (init && !init_channel(p, parent, 1)) return 0;
  if (parent == 2) {
    unsigned current;
    if (!clock_path(p, &current) || !check_pll(p)) return 0;
    if (current != parent) return fault(p, "parent", current);
    p->configured = 1;
    p->source = parent;
  }
  p->stopped = 1;
  p->owned = 1;
  put(p, CONTROL, control);
  put(p, SLAVE, slave);
  put(p, FIFO_CLEAR, FIFO_CLEAR_CHANNEL);
  put(p, LENGTH, length);
  if (count == 2)
    put(p, AUX, rx);
  put(p, COUNT, count);
  if ((v = reg(p, CONTROL)) != control)
    return fault(p, "control", v);
  if ((v = reg(p, SLAVE)) != slave)
    return fault(p, "address", v);
  if ((v = reg(p, LENGTH)) != length)
    return fault(p, "length", v);
  if (count == 2 && (v = reg(p, AUX)) != rx)
    return fault(p, "aux", v);
  if ((v = reg(p, COUNT)) != count)
    return fault(p, "count", v);
  for (unsigned i = 0; i < tx; i++) {
    uint8_t byte = commands[op].tx[i];
#ifdef R1_WHEEL_STARTUP
    if (op == SET_MODE && i == 1)
      byte = state.phase == STANDBY ? state.mode & 0xf0 : (state.mode & 0xc0) | 0x2c;
#endif
    put(p, DATA, byte);
  }
  /* Setup may have taken several register writes. Recheck ownership
   * before starting, including status that arrived while staging data. */
  if (!channels_idle(p)) return 0;
  if ((v = reg(p, MASK))) return fault(p, "mask", v);
  if ((v = reg(p, STATUS) & INTR_ALL)) return fault(p, "pending", v);
  if ((v = reg(p, CONTROL)) != control) return fault(p, "control", v);
  uint64_t before_start = now_us();
  if (before_start == UINT64_MAX || before_start < start ||
      before_start - start >= TIMEOUT_US)
    return fault(p, "late", 0);
  put(p, START, TRANSAC_START);
  int late = 0;
  for (unsigned i = 0; i < POLL_LIMIT; i++) {
    unsigned status = reg(p, STATUS) & INTR_ALL;
    if (status & ~DONE) {
      if (wheel && status == 2) observe_reset_pin();
      return fault(p, "bus", status);
    }
    if (status == DONE || !(i & 31)) {
      uint64_t now = now_us();
      if (now == UINT64_MAX || now < before_start)
        return fault(p, "timeout", status);
      if (now - start >= TIMEOUT_US) {
        /* Completion may race the clock read. Recheck the owned
         * transaction before deciding that the bus is still busy. */
        if (op != XYZ || !completed_xyz(p))
          return fault(p, "timeout", status);
        status = DONE;
        late = 1;
      }
    }
    if (!status || (reg(p, START) & TRANSAC_START))
      continue;
    unsigned fifo = reg(p, FIFO_STAT);
    int pio = op == READ_FIRST || op == READ_SECOND || op == READ_KEYS;
#ifdef R1_WHEEL_STARTUP
    if (wheel && count == 2 && tx == 1 && rx) pio = 1;
#endif
    if (fifo == 1 && parent == 2 && pio) {
      /* R1 I2C4 returned 0x01 after DONE. Rabbit i2c-mtk.c and the
       * MT6765 preloader use the programmed length for PIO reads. */
      if ((v = reg(p, LENGTH)) != length) return fault(p, "length", v);
      if ((v = reg(p, COUNT)) != count) return fault(p, "count", v);
      if (count == 2 && (v = reg(p, AUX)) != rx) return fault(p, "aux", v);
      if (!channels_idle(p)) return 0;
      if ((v = reg(p, STATUS) & INTR_ALL) != DONE) return fault(p, "bus", v);
    } else if (((fifo >> 4) & 15) != rx) {
      return fault(p, "size", fifo);
    }
    for (unsigned j = 0; j < rx; j++) {
      /* Stop before another DATA access if the observed status changes
       * early. A constant 0x01 alone cannot prove packet integrity. */
      if (fifo == 1 && j && (v = reg(p, FIFO_STAT)) != fifo)
        return fault(p, "size", (j << 16) | v);
      out[j] = (uint8_t)reg(p, DATA);
    }
    if (depth(p) || (reg(p, STATUS) & INTR_ALL) != DONE)
      return fault(p, "drain", reg(p, FIFO_STAT));
    uint64_t end = now_us();
    if (end == UINT64_MAX || end < before_start)
      return fault(p, "timeout", status);
    late |= end - start >= TIMEOUT_US;
    if (late && (op != XYZ || !completed_xyz(p) || depth(p)))
      return fault(p, "timeout", status);
    put(p, STATUS, DONE);
    if (late && (reg(p, STATUS) & INTR_ALL)) return fault(p, "pending", status);
    p->stopped = 0;
    if (late) {
      ++state.observed.late;
      return fault(p, "late read", status);
    }
    p->status = (struct r1_sensor_status){0};
    return 1;
  }
  return fault(p, "poll", 0);
}

#ifdef R1_WHEEL_STARTUP
/* Rabbit och1970.c probe and Init. One transaction per tick keeps the
 * touch and keypad poll active. Each interval exceeds the 10 ms dwell. */
static int wheel_start(void) {
  uint8_t value;
  switch (state.phase) {
  case CHECK_PIN:
  case RELEASE_PIN:
    if (!transfer(PIN, NULL)) return 0;
    break;
  case IDENTIFY:
  case CHECK_ID:
    if (!transfer(WIA, &value)) return 0;
    /* The R1 board tree assigns 0x0d exclusively to OCH1970. Rabbit
     * and r1metal patch 0071 read one byte and specify no ID literal.
     * These are transport checks, not a chip identification algorithm. */
    if (!value || value == 0xff || (state.phase == CHECK_ID && value != state.wia)) {
      state.wheel.status.stage = 'I';
      return fault(&state.wheel, "WIA", value);
    }
    state.wia = value;
    break;
  case READ_MODE:
    if (!transfer(MODE, &state.mode)) return 0;
    unsigned rate = state.mode & 15;
    if (rate > 1 && (rate & 1)) {
      state.wheel.status.stage = 'M';
      return fault(&state.wheel, "mode", state.mode);
    }
    break;
  case STANDBY:
  case CONTINUOUS:
    if (!transfer(SET_MODE, NULL)) return 0;
    break;
  case VERIFY_MODE:
    if (!transfer(MODE, &value)) return 0;
    if (value != ((state.mode & 0xc0) | 0x2c)) {
      state.wheel.status.stage = 'M';
      return fault(&state.wheel, "mode", value);
    }
    break;
  case RUN: return 1;
  }
  ++state.phase;
  return 1;
}
#endif

static int sample_touch(struct r1_touch *touch) {
  if (!ready(&state.gpio, GPIO)) {
    state.panel.status.stage = 'G';
    fault(&state.panel, "GPIO", 0);
    return -1;
  }
  /* Observe DT keypad column 0 without selecting a pin function or
   * synthesizing a button. GPIO93 is bit 29 of the third 32-bit bank. */
  struct r1_column_stats *column = &state.column;
  unsigned level = (load(&state.gpio, 0x220) >> 29) & 1;
  if (!column->sampled) {
    column->mode = (load(&state.gpio, 0x3b0) >> 20) & 15;
    column->output = (load(&state.gpio, 0x20) >> 29) & 1;
    column->sampled = 1;
  } else if (column->high && !level) {
    ++column->falling;
  }
  column->high = level;
  /* Observe a high level before each falling edge. A held IRQ must never
   * replay a stale packet as another press or release. */
  if (load(&state.gpio, DIN) & 1) {
    state.armed = 1;
    return 0;
  }
  if (!state.armed)
    return 0;
  state.armed = 0;
  ++state.edges;
  uint8_t first[7], extra[8];
  if (!transfer(FIRST, NULL) || !transfer(READ_FIRST, first))
    return -1;
  unsigned more = 0;
  int framed = first[6] == 0xab && first[0] != 0xab;
  if (framed && (first[5] & 0x7f) == 2) {
    more = (first[5] & 0x80) ? 8 : 6;
    if (!transfer(SECOND, NULL) ||
        !transfer(more == 8 ? READ_KEYS : READ_SECOND, extra))
      return -1;
  }
  struct r1_touch decoded;
  int valid = r1_cst328(&decoded, first, sizeof first, extra, more);
  /* As in the vendor OUT_PROCESS path, finish even a discarded report.
   * A short or failed transport above never gets an acknowledgement. */
  if (!transfer(ACK, NULL))
    return -1;
  /* The IRQ can return high after ACK and fall for the next report
   * before the next poll. Only rearm here. A release still requires
   * its own validated packet on a subsequent low sample. */
  /* The first read can still see the interrupt for the packet just
   * acknowledged. Catch a short high interval before returning to Screen.
   * Bound both time and reads even if the monotonic timer fails. */
  uint64_t ack_time = now_us();
  for (unsigned i = 0; i < 1024; ++i) {
    if (load(&state.gpio, DIN) & 1) {
      state.armed = 1;
      break;
    }
    if (ack_time == UINT64_MAX || now_us() - ack_time >= 250) break;
  }
  if (!valid) {
    state.panel.status.stage = 'R';
    fault(&state.panel, framed ? "packet" : "frame", first[5] << 8 | first[6]);
    return -1;
  }
  if (!decoded.count || (decoded.count == 1 && !decoded.points[0].active)) {
    ++state.observed.releases;
  } else if (decoded.count == 1) {
    ++state.observed.contacts;
    state.observed.x = decoded.points[0].x;
    state.observed.y = decoded.points[0].y;
  }
  *touch = decoded;
  return 1;
}
#endif

int r1_sensors(uint64_t ms, struct r1_touch *touch, int *steps) {
  if (touch)
    *touch = (struct r1_touch){0};
  if (steps)
    *steps = 0;
  if (!touch || !steps)
    return -1;
#if defined(R1_PHYSICAL) || defined(R1_SENSOR_TEST)
  int result = sample_touch(touch);
  int detected = 0;
  if (!state.angle.valid || ms < state.wheel_ms || ms - state.wheel_ms >= 100)
    state.wheel_pending = 0;
  /* Leave setup and the sensor's measurement mode unchanged. Poll more often while turning. */
  unsigned interval = r1_wheel_interval_ms(&state.angle, ms);
  if (!state.sampled || ms < state.wheel_ms || ms - state.wheel_ms >= interval) {
    uint8_t xyz[8];
    state.sampled = 1;
    state.wheel_ms = ms;
#ifdef R1_WHEEL_STARTUP
    if (state.phase != RUN) {
      if (!state.wheel.stopped && !wheel_start()) state.wheel.stopped = 1;
      return result;
    }
#endif
    if (transfer(XYZ, xyz)) {
      detected = r1_och1970(&state.angle, ms, xyz, sizeof xyz);
      if (state.angle.valid) ++state.observed.samples;
    } else
      state.angle.valid = 0;
  }
  if (!state.angle.valid) state.wheel_pending = 0;
  *steps = r1_wheel_dispatch(&state.wheel_pending, detected);
  if (*steps > 0) ++state.observed.forward;
  if (*steps < 0) ++state.observed.backward;
  return result;
#else
  (void)ms;
  return 0;
#endif
}


struct r1_sensor_status r1_sensor_status(int wheel) {
#if defined(R1_PHYSICAL) || defined(R1_SENSOR_TEST)
  struct port *p = wheel ? &state.wheel : &state.panel;
  if (p->status.reason)
    return p->status;
  if (wheel)
    return (struct r1_sensor_status){state.angle.valid ? "sample" : "idle", 0, 0};
  return (struct r1_sensor_status){state.edges ? "report" : "waiting",
                                   state.edges, 0};
#else
  (void)wheel;
  return (struct r1_sensor_status){"disabled", 0, 0};
#endif
}

struct r1_setup r1_sensor_setup(int wheel) {
#if defined(R1_PHYSICAL) || defined(R1_SENSOR_TEST)
  return wheel ? state.wheel.setup : state.panel.setup;
#else
  (void)wheel;
  return (struct r1_setup){0};
#endif
}

struct r1_observation r1_observation(void) {
#if defined(R1_PHYSICAL) || defined(R1_SENSOR_TEST)
  return state.observed;
#else
  return (struct r1_observation){0};
#endif
}

struct r1_column_stats r1_column(void) {
#if defined(R1_PHYSICAL) || defined(R1_SENSOR_TEST)
  return state.column;
#else
  return (struct r1_column_stats){0};
#endif
}
