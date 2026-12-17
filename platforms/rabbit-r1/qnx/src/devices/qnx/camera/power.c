#include "power.h"

#if !defined(R1_CAMERA_POWER) && !defined(R1_POWER_MODEL)
enum r1_power_result r1_power_on(struct r1_camera_power *p,
                                 const struct r1_power_owner *o) {
  (void)p;
  (void)o;
  return R1_POWER_DISABLED;
}
enum r1_power_result r1_power_off(struct r1_camera_power *p) {
  (void)p;
  return R1_POWER_DISABLED;
}
#else
#if defined(R1_CAMERA_POWER) && (defined(R1_POWER_MODEL) || !defined(__aarch64__))
#error Physical R1 power requires AArch64 and excludes the host model
#endif

typedef volatile uint32_t *Gpio;
#ifdef R1_POWER_MODEL
uint32_t r1_power_model_read(Gpio, unsigned);
void r1_power_model_write(Gpio, unsigned, uint32_t);
#define read_gpio r1_power_model_read
#define write_gpio r1_power_model_write
#else
static uint32_t read_gpio(Gpio bank, unsigned offset) {
  uint32_t value = bank[offset / 4];
  __asm__ volatile("dsb sy" ::: "memory");
  return value;
}
static void write_gpio(Gpio bank, unsigned offset, uint32_t value) {
  __asm__ volatile("dsb sy" ::: "memory");
  bank[offset / 4] = value;
  __asm__ volatile("dsb sy" ::: "memory");
}
#endif

/* MT6765 GPIO. MWR modifies one mode nibble, SET/CLR one output bit.
 * GPIO99 CMMCLK0, GPIO165 rear0 VCAMA enable, GPIO97 PDN, GPIO101 RST.
 * Require inactive GPIO outputs for all control lines. Do not take over
 * firmware-configured alternate functions or guess at pad configuration. */
enum {
  MODE96 = 0x3c0, MODE160 = 0x440, DIR96 = 0x30, DIR160 = 0x50,
  OUT96 = 0x130, OUT160 = 0x150, SET = 4, CLR = 8, MWR = 12,
  PDN = 1u << 1, RST = 1u << 5, AVDD = 1u << 5, MCLK_SHIFT = 12,
  SERVICE_US = 20000
};

static int inactive(Gpio bank) {
  return !(read_gpio(bank, MODE96) & 0x00707070u) &&
         !(read_gpio(bank, MODE160) & 0x00700000u) &&
         (read_gpio(bank, DIR96) & (PDN | RST)) == (PDN | RST) &&
         (read_gpio(bank, DIR160) & AVDD) &&
         !(read_gpio(bank, OUT96) & (PDN | RST | (1u << 3))) &&
         !(read_gpio(bank, OUT160) & AVDD);
}

static int output(Gpio bank, unsigned offset, unsigned bit, int on) {
  write_gpio(bank, offset + (on ? SET : CLR), bit);
  uint32_t value = read_gpio(bank, offset);
  return value == UINT32_MAX || !!(value & bit) != on;
}

enum step { TG0, MCLK, IO_RAIL, DIGITAL_RAIL, ANALOG_PIN, PDN_PIN, RESET_PIN };
/* Rabbit imgsensor_cfg_table.c HI846, microseconds. imgsensor_hw.c
 * waits after each enable and before each disable, plus 5 ms after on. */
static const unsigned wait_us[] = {0, 1000, 5000, 5000, 5000, 10000, 10000};
enum { STEPS = sizeof wait_us / sizeof wait_us[0] };

static int service(enum step step) {
  return step == TG0 || step == IO_RAIL || step == DIGITAL_RAIL;
}

static int change(const struct r1_power_owner *o, enum step step, int on) {
  switch (step) {
  case TG0: return o->tg0(o->ctx, 24000000, on, SERVICE_US);
  case MCLK:
    write_gpio(o->gpio, MODE96 + MWR, (8u | (unsigned)on) << MCLK_SHIFT);
    return ((read_gpio(o->gpio, MODE96) >> MCLK_SHIFT) & 7u) != (unsigned)on;
  case IO_RAIL: return o->rail(o->ctx, o->rails.vcamio, 1800000, on, SERVICE_US);
  case DIGITAL_RAIL: return o->rail(o->ctx, o->rails.vcamd, 1200000, on, SERVICE_US);
  case ANALOG_PIN: return output(o->gpio, OUT160, AVDD, on);
  case PDN_PIN: return output(o->gpio, OUT96, PDN, on);
  case RESET_PIN: return output(o->gpio, OUT96, RST, on);
  }
  return -1;
}

static enum r1_power_result quarantine(struct r1_camera_power *p) {
  p->quarantined = 1;
  return R1_POWER_QUARANTINED;
}

enum r1_power_result r1_power_off(struct r1_camera_power *p) {
  if (!p) return R1_POWER_INVALID;
  if (p->quarantined || p->depth > STEPS) return quarantine(p);
  const struct r1_power_owner *o = &p->owner;
  while (p->depth) {
    enum step step = (enum step)(p->depth - 1);
    /* Do not remove a prerequisite under a still-live dependent. */
    if ((wait_us[step] && o->delay_us(o->ctx, wait_us[step])) ||
        change(o, step, 0)) return quarantine(p);
    --p->depth;
  }
  p->owner = (struct r1_power_owner){0};
  return R1_POWER_OK;
}

enum r1_power_result r1_power_on(struct r1_camera_power *p,
                                 const struct r1_power_owner *o) {
  if (!p) return R1_POWER_INVALID;
  if (p->quarantined) return R1_POWER_QUARANTINED;
  if (p->depth) return R1_POWER_BUSY;
  if (!o || !o->tg0 || !o->rail || !o->delay_us || !o->gpio ||
      (uintptr_t)o->gpio % 4 || o->gpio_bytes < 4096 ||
      (uintptr_t)o->gpio > UINTPTR_MAX - 4095) return R1_POWER_INVALID;
  const struct r1_power_rails *r = &o->rails;
  if (!r->vcamio || !r->vcamd || r->vcamio == UINT32_MAX ||
      r->vcamd == UINT32_MAX || r->vcamio == r->vcamd ||
      r->cam0_vcamio != r->vcamio || r->cam0_vcamd != r->vcamd ||
      r->cam0_vcama != r->vcamd) return R1_POWER_WIRING;
  if (!inactive(o->gpio)) return R1_POWER_PINS;

  p->owner = *o;
  enum r1_power_result error = R1_POWER_DELAY;
  for (unsigned i = 0; i < STEPS; ++i) {
    enum step step = (enum step)i;
    int rc = change(&p->owner, step, 1);
    if (rc && service(step)) {
      if (rc < 0) return quarantine(p);
      error = R1_POWER_SERVICE;
      goto unwind;
    }
    /* GPIO writes can have taken effect despite a failed readback. */
    ++p->depth;
    if (rc) {
      error = R1_POWER_PINS;
      goto unwind;
    }
    if (wait_us[i] && p->owner.delay_us(p->owner.ctx, wait_us[i])) goto unwind;
  }
  if (!p->owner.delay_us(p->owner.ctx, 5000)) return R1_POWER_OK;
unwind:
  return r1_power_off(p) == R1_POWER_OK ? error : R1_POWER_QUARANTINED;
}
#endif
