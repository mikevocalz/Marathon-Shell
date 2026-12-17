#include "sidekey.h"
#include <time.h>
#ifdef R1_SIDEKEY_PHYSICAL
#include "../time-source.h"
#endif

#if defined(R1_SIDEKEY_PHYSICAL) && (defined(R1_SIDEKEY_TEST) || defined(R1_VM_FIXTURE))
#error Select one side key backend
#endif

#if defined(R1_SIDEKEY_PHYSICAL)
#if !defined(__QNXNTO__) || !defined(__aarch64__)
#error R1 side key hardware requires QNX AArch64
#endif
#include <stddef.h>
#include <sys/mman.h>

/* The R1 startup checks the keypad base and DT mapping of code 1
 * to KEY_POWER. Rabbit mtk-kpd.c reads active-low KP_MEM1 with readw.
 * No keypad clock, debounce or interrupt configuration is changed. */
static int keypad(void) {
  static volatile const uint16_t *mem;
  if (!mem)
    mem = mmap_device_memory(NULL, 4096, PROT_READ | PROT_NOCACHE, 0, 0x10010000);
  if (!mem || mem == MAP_FAILED) return -1;
  uint16_t value = mem[4 / sizeof *mem];
  __asm__ volatile("dmb osh" ::: "memory");
  return value;
}
static volatile uint32_t *wrapper;
static int connect_wrapper(void) {
  if (!wrapper) {
    void *p = mmap_device_memory(NULL, 4096, PROT_READ | PROT_WRITE | PROT_NOCACHE,
                                 0, 0x1000d000);
    if (!p || p == MAP_FAILED)
      return 0;
    wrapper = p;
  }
  return 1;
}
static uint32_t load_reg(unsigned offset) {
  uint32_t value = wrapper[offset / 4];
  __asm__ volatile("dmb osh" ::: "memory");
  return value;
}
static void store_reg(unsigned offset, uint32_t value) {
  __asm__ volatile("dmb osh" ::: "memory");
  wrapper[offset / 4] = value;
  __asm__ volatile("dsb osh" ::: "memory");
}
#elif defined(R1_SIDEKEY_TEST)
extern int keypad(void);
extern int connect_wrapper(void);
extern uint32_t load_reg(unsigned offset);
extern void store_reg(unsigned offset, uint32_t value);
#else
enum r1_key_event r1_key_event(uint64_t ms) {
  (void)ms;
  return 0;
}
#endif

#if defined(R1_SIDEKEY_PHYSICAL) || defined(R1_SIDEKEY_TEST)
/* Rabbit 8167c8c1, drivers/soc/mediatek/mtk-pmic-wrap.c, mt6765_regs
 * and pwrap_read16. The default build is read-only. R1_AUDIO_PMIC adds
 * serialized codec access. No IRQ acknowledgement or wrapper setup. */
enum {
  WACS2_EN = 0x9c, INIT_DONE2 = 0xa0,
  CMD = 0xc20, RDATA = 0xc24, VLDCLR = 0xc28,
  INITIALIZED = 1u << 22, REQUEST = 1u << 19, FSM = 7u << 16,
  VALID = 6u << 16, SWCID = 0x0a, TOPSTATUS = 0x24
};

/* A busy wrapper before submission is retryable. After submission the
 * response belongs to us until completion, so any ambiguity is terminal. */
enum { RETRY_LATER = -2, STOPPED = -1 };
static int read_pmic(unsigned reg) {
  /* Wait briefly for the preceding acknowledgement to settle. Never clear
   * an outstanding response that we did not request. */
  unsigned i;
  for (i = 0; i < 1024; ++i) {
    uint32_t status = load_reg(RDATA);
    if (!(status & INITIALIZED) || status == UINT32_MAX)
      return RETRY_LATER;
    if (!(status & (REQUEST | FSM)))
      break;
  }
  if (i == 1024)
    return RETRY_LATER;
  store_reg(CMD, (reg >> 1) << 16);
  for (i = 0; i < 1024; ++i) {
    uint32_t status = load_reg(RDATA);
    if (!(status & INITIALIZED) || status == UINT32_MAX)
      return -1;
    if ((status & FSM) == VALID) {
      store_reg(VLDCLR, 1);
      return (int)(status & 0xffff);
    }
  }
  return -1;
}

#ifdef R1_POWER_SAMPLES
static struct r1_battery battery;
const struct r1_battery *r1_battery_state(void) { return &battery; }
#endif
static struct r1_key_stats stats;
struct r1_key_stats r1_key_stats(void) { return stats; }

static int stopped;
#ifdef R1_AUDIO_PMIC
#include "audio-pmic.inc"
#ifdef R1_RADIO_PMIC
#include "radio-pmic.inc"
#endif
#endif
static int sample_key(uint64_t ms) {
  /* A late response after timeout has ambiguous ownership. Stop until the
   * worker restarts instead of issuing a new command or resetting the bus. */
  static uint64_t failed_at;
  static int waiting;
  if (stopped)
    return STOPPED;
  if (waiting && ms >= failed_at && ms - failed_at < 500)
    return RETRY_LATER;
  waiting = 1;
  failed_at = ms;
  if (!connect_wrapper() || load_reg(WACS2_EN) != 1 || load_reg(INIT_DONE2) != 1)
    return RETRY_LATER;
  int id = read_pmic(SWCID);
  if (id == RETRY_LATER)
    return RETRY_LATER;
  if (id < 0 || (id >> 8) != 0x57) {
    stopped = 1;
    return -1;
  }
  int value = read_pmic(TOPSTATUS);
  if (value == RETRY_LATER)
    return RETRY_LATER;
  if (value < 0 || value == 0xffff) {
    stopped = 1;
    return -1;
  }
  /* include/linux/mfd/mt6357/registers.h: PWRKEY_DEB mask 1, shift 1.
   * Active low inferred from the PMIC key driver. Verify on the target. */
#ifdef R1_POWER_SAMPLES
  /* Reuse this owner's verified, idle wrapper. A response timeout
   * invalidates the channel for both users until the worker exits. */
  if (r1_battery_poll(&battery,ms,read_pmic) == STOPPED) {
    stopped = 1;
    return STOPPED;
  }
#endif
#if defined(R1_SIDEKEY_PHYSICAL)
  static int done, trials, sample[7];
  static unsigned at;
  static const unsigned regs[]={0x592,0x594,0x596,0x598,0x59c,0x59e,0x592};
  if(!done && trials<3 && ms>300 && ms<12000){
    int v=read_pmic(regs[at]);
    if(v==STOPPED){ stopped=1; return STOPPED; }
    if(v>=0){
      sample[at++]=v;
      if(at==7){
        ++trials; at=0;
        int64_t utc=rtc_seconds(sample);
        if(utc && time(NULL)<1767225600){
          struct timespec ts={.tv_sec=utc,.tv_nsec=0};
          if(!clock_settime(CLOCK_REALTIME,&ts))done=1;
        } else if(utc) done=1;
      }
    }
  }
#endif
  waiting = 0;
  stats.level = (value >> 1) & 1;
  return !stats.level;
}

enum r1_key_event r1_key_event(uint64_t ms) {
  enum { RELEASE_MS = 60, HOLD_MS = 1200, MAX_GAP_MS = 250 };
  static uint64_t last, since;
  static int armed, previous = -1, pending, failed;
  int gap = ms < last || ms - last > MAX_GAP_MS;
  if (last && ms > last && ms - last > stats.max_gap)
    stats.max_gap = ms - last > 9999 ? 9999 : (unsigned)(ms - last);
  if (gap) {
    armed = pending = 0;
    previous = -1;
  }
  last = ms;
#ifdef R1_AUDIO_PMIC
  int pmic = RETRY_LATER;
  if (!pthread_mutex_lock(&wrapper_lock)) {
    pmic = sample_key(ms);
    pthread_mutex_unlock(&wrapper_lock);
  }
#else
  int pmic = sample_key(ms);
#endif
  int matrix = keypad();
  if (matrix >= 0) stats.matrix_low |= (unsigned)(~matrix) & 0xffffu;
  /* Rabbit maps bit 1 to KEY_POWER. Bit 10 is unmapped. K0402
   * is cumulative. Rabbit's mtk-kpd.c skips unmapped positions.
   * Require the mapped key itself for the entire mixed gesture. */
  static int released, active, mixed, prior_extra;
  int valid = matrix >= 0 && (matrix | 0x0402) == 0xffff;
  int extra = valid && !(matrix & 0x0400);
  int up = valid && (matrix & 2);
  if (matrix == 0xfffd) stats.seen_single = 1;
  if (matrix == 0xfbff) stats.seen_extra = 1;
  if (matrix == 0xfbfd) stats.seen_both = 1;
  int lost = active && !valid;
  stats.matrix = !valid ? '?' : up ? 'U' : 'D';
  /* A failed PMIC read must never produce a hold. A complete keypad
   * click during an outage may still activate a tab. Discard transitions
   * spanning a source change, broken matrix sample or scheduling gap. */
  static int offline;
  int fallback = pmic < 0;
  if (fallback != offline || (fallback && !valid)) {
    released = armed = pending = active = mixed = prior_extra = 0;
    previous = -1;
    offline = fallback;
  }
  if (gap || !valid) released = 0;
  if (up) released = 1;
  int pressed = released && valid && !up;
  /* An extra edge cannot extend a partial press into a power hold. */
  if (pressed && prior_extra) mixed = 1;
  if (extra && (pressed || active || pending || pmic == 1 || previous == 1))
    mixed = 1;
  prior_extra = extra;
  static uint64_t matrix_since;
  if (pressed && !active) {
    matrix_since = ms;
    ++stats.matrix_presses;
  }
  active = pressed;
  int down = pmic == 1 || pressed;
  if (pmic < 0 || lost) {
    if (!failed) ++stats.faults;
    failed = 1;
    if (lost || !valid) {
      armed = pending = 0;
      previous = -1;
      return R1_KEY_FAULT;
    }
  } else failed = 0;
  /* A hold must remain asserted on one source for its full duration. */
  static unsigned continuous;
  unsigned sources = (pmic == 1 ? 1u : 0u) | (pressed ? 2u : 0u);
  /* Preserve the preceding interval on the release sample. */
  if (down) continuous = previous == 1 ? continuous & sources : sources;
  if (down != previous) {
    uint64_t held = ms - since;
    int click = previous == 1 && armed && held >= 30 && held <= 650;
    if (previous == 0 && down) ++stats.presses;
    previous = down;
    since = ms;
    if (!down) {
      pending = click ? (held < 50 ? R1_KEY_BRIEF : R1_KEY_CLICK) : 0;
      armed = 0;
    } else {
      pending = 0;
      if (armed && !offline) return R1_KEY_DOWN;
    }
  }
  if (!down && ms - since >= RELEASE_MS) {
    armed = 1;
    enum r1_key_event event = (offline || (mixed && !(continuous & 2u)))
                                ? R1_KEY_BRIEF : pending;
    mixed = 0;
    if (pending) {
      pending = 0;
      ++stats.clicks;
      return event;
    }
  }
  if (offline) return R1_KEY_FAULT;
  /* A PMIC edge can lead the matrix. Count each uninterrupted interval
   * separately, never combine two partial presses to reach the threshold. */
  int mapped_hold = pressed && ms - matrix_since >= HOLD_MS;
  int pmic_hold = !mixed && (continuous & 1u) && ms - since >= HOLD_MS;
  if (down && armed && (mapped_hold || pmic_hold)) {
    armed = 0;
    return R1_KEY_HOLD;
  }
  return R1_KEY_IDLE;
}
#endif
