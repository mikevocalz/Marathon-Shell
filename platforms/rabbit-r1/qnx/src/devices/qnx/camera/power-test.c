#include "power.h"
#include <assert.h>
#include <stdio.h>

#ifndef R1_POWER_MODEL
int main(void) {
  assert(r1_power_on(NULL, NULL) == R1_POWER_DISABLED);
  assert(r1_power_off(NULL) == R1_POWER_DISABLED);
  puts("PASS camera power disabled");
}
#else
/* Each signed operation is a distinct acquisition or release. Delay events
 * use their actual duration. Compare every operation including rollback. */
enum { TG = 1, CLK, IO, DIGITAL, ANALOG, PD, RESET };
static const int trace[] = {
  TG, CLK, 1000, IO, 5000, DIGITAL, 5000, ANALOG, 5000, PD, 10000, RESET,
  10000, 5000,
  10000, -RESET, 10000, -PD, 5000, -ANALOG, 5000, -DIGITAL, 5000, -IO,
  1000, -CLK, -TG
};
enum { ON = 14, TOTAL = sizeof trace / sizeof trace[0] };
static struct model {
  uint32_t bank[1024];
  unsigned index, fail, reads;
  int uncertain;
} m;

static int event(int value) {
  assert(m.index < TOTAL && trace[m.index] == value);
  unsigned i = m.index++;
  if (i != m.fail) return 0;
  if (i < ON && !m.uncertain) {
    static const unsigned rollback[ON] = {
      TOTAL, 24, 24, 24, 22, 22, 20, 18, 18, 16, 16, 14, 14, 14
    };
    m.index = rollback[i];
  }
  return 1;
}
uint32_t r1_power_model_read(volatile uint32_t *bank, unsigned offset) {
  assert(bank == m.bank && offset < 4096 && !(offset % 4));
  ++m.reads;
  return bank[offset / 4];
}
void r1_power_model_write(volatile uint32_t *bank, unsigned off, uint32_t v) {
  assert(bank == m.bank);
  if (off == 0x3cc) {
    assert(v == 0x9000 || v == 0x8000);
    if (!event(v == 0x9000 ? CLK : -CLK))
      bank[0x3c0 / 4] = (bank[0x3c0 / 4] & ~0x7000u) | (v & 0x7000);
    return;
  }
  assert(off == 0x134 || off == 0x138 || off == 0x154 || off == 0x158);
  int op = off >= 0x150 ? ANALOG : v == 2 ? PD : RESET;
  assert(v == (op == PD ? 2u : 32u));
  int set = (off & 15) == 4;
  if (!event(set ? op : -op)) {
    volatile uint32_t *reg = bank + (off & ~15u) / 4;
    *reg = set ? *reg | v : *reg & ~v;
  }
}
static int vote(int op, int on, unsigned timeout) {
  assert(timeout == 20000);
  return event(on ? op : -op) ? (m.uncertain ? -1 : 1) : 0;
}
static int clock_vote(void *ctx, unsigned hz, int on, unsigned timeout) {
  assert(ctx == &m && hz == 24000000);
  return vote(TG, on, timeout);
}
static int rail_vote(void *ctx, uint32_t phandle, unsigned uv, int on,
                     unsigned timeout) {
  assert(ctx == &m && (phandle == 0x89 || phandle == 0x8a));
  assert(uv == (phandle == 0x89 ? 1200000u : 1800000u));
  return vote(phandle == 0x89 ? DIGITAL : IO, on, timeout);
}
static int delay(void *ctx, unsigned us) {
  assert(ctx == &m);
  return event((int)us);
}
static struct r1_power_owner setup(unsigned fail) {
  m = (struct model){.fail = fail};
  m.bank[0x30 / 4] = 0x22;
  m.bank[0x50 / 4] = 0x20;
  m.bank[0x130 / 4] = 0x80000001;
  m.bank[0x150 / 4] = 0x80000001;
  m.bank[0x3c0 / 4] = 0x11000001;
  return (struct r1_power_owner){
    &m, m.bank, sizeof m.bank, {0x8a, 0x89, 0x8a, 0x89, 0x89},
    clock_vote, rail_vote, delay
  };
}
static void clean(struct r1_camera_power *p) {
  assert(!p->depth && !p->quarantined && !p->owner.gpio);
  assert(m.bank[0x130 / 4] == 0x80000001);
  assert(m.bank[0x150 / 4] == 0x80000001);
  assert(m.bank[0x3c0 / 4] == 0x11000001);
  assert(r1_power_off(p) == R1_POWER_OK);
}
static void blocked(struct r1_camera_power *p, struct r1_power_owner *o) {
  unsigned before = m.index;
  assert(p->quarantined && r1_power_off(p) == R1_POWER_QUARANTINED);
  assert(r1_power_on(p, o) == R1_POWER_QUARANTINED && before == m.index);
}

int main(void) {
  struct r1_camera_power p = {0};
  struct r1_power_owner o = setup(TOTAL);
  assert(r1_power_on(NULL, &o) == R1_POWER_INVALID);
  assert(r1_power_off(NULL) == R1_POWER_INVALID);
  assert(r1_power_on(&p, NULL) == R1_POWER_INVALID);
  o.gpio_bytes = 4095;
  assert(r1_power_on(&p, &o) == R1_POWER_INVALID);
  o = setup(TOTAL);
  o.rail = NULL;
  assert(r1_power_on(&p, &o) == R1_POWER_INVALID);
  const struct r1_power_rails bad[] = {
    {1, 1, 1, 1, 1}, {0, 2, 0, 2, 2}, {1, UINT32_MAX, 1, UINT32_MAX, UINT32_MAX},
    {1, 2, 2, 1, 1}, {1, 2, 1, 2, 3}, {1, 2, 1, 2, 1}, {1, 2, 1, 1, 2}
  };
  for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
    o = setup(TOTAL);
    o.rails = bad[i];
    assert(r1_power_on(&p, &o) == R1_POWER_WIRING && !m.reads && !m.index);
  }
  unsigned pins[][2] = {{0x3c0, 0x10}, {0x3c0, 0x1000}, {0x3c0, 0x100000},
                        {0x440, 0x100000}, {0x30, 2}, {0x50, 32},
                        {0x130, 32}, {0x150, 32}};
  for (unsigned i = 0; i < sizeof pins / sizeof pins[0]; ++i) {
    o = setup(TOTAL);
    m.bank[pins[i][0] / 4] ^= pins[i][1];
    assert(r1_power_on(&p, &o) == R1_POWER_PINS && !m.index);
  }
  for (unsigned i = 0; i < 2; ++i) {
    o = setup(TOTAL);
    assert(r1_power_on(&p, &o) == R1_POWER_OK && m.index == ON);
    assert(r1_power_on(&p, &o) == R1_POWER_BUSY);
    o.rails.vcamd = 0;
    assert(r1_power_off(&p) == R1_POWER_OK && m.index == TOTAL);
    clean(&p);
  }
  /* A rollback starts at the reverse entry for the last attempted pin
   * or successfully acquired service. */
  for (unsigned i = 0; i < ON; ++i) {
    o = setup(i);
    int op = trace[i];
    int service = op == TG || op == IO || op == DIGITAL;
    enum r1_power_result expected = service ? R1_POWER_SERVICE :
      op >= 1000 ? R1_POWER_DELAY : R1_POWER_PINS;
    assert(r1_power_on(&p, &o) == expected);
    assert(m.index == TOTAL);
    clean(&p);
    if (service) {
      o = setup(i);
      m.uncertain = 1;
      assert(r1_power_on(&p, &o) == R1_POWER_QUARANTINED && m.index == i + 1);
      blocked(&p, &o);
      p = (struct r1_camera_power){0};
    }
  }
  for (unsigned i = ON; i < TOTAL; ++i) {
    o = setup(i);
    assert(r1_power_on(&p, &o) == R1_POWER_OK);
    assert(r1_power_off(&p) == R1_POWER_QUARANTINED && m.index == i + 1);
    blocked(&p, &o);
    p = (struct r1_camera_power){0};
  }
  puts("PASS R1 camera power sequencing, ownership, rollback and quarantine");
}
#endif
