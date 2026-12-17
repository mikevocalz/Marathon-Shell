#include "battery.h"
#include <assert.h>
#include <stddef.h>

#if defined(R1_SIDEKEY_PHYSICAL)
#error Host battery tests must not access a board
#endif

static unsigned expected, calls;
static int reply;

static int sample(unsigned reg) {
  assert(expected && reg == expected);
  assert(reg == 0x0a88 || reg == 0x10a2);
  expected = 0;
  ++calls;
  return reply;
}

static void poll(struct r1_battery *b, uint64_t ms, unsigned reg,
                 int word, int result) {
  unsigned before = calls;
  expected = reg;
  reply = word;
  assert(r1_battery_poll(b, ms, sample) == result);
  assert(!expected && calls == before + !!reg);
}

static void normal(void) {
  struct r1_battery b = {0};
  assert(r1_battery_charger(&b, 0) == -1 && r1_battery_mv(&b, 0) == -1);
  poll(&b, 0, 0xa88, 0x0f, 0);
  assert(r1_battery_charger(&b, 0) == 0);
  for (unsigned i = 0; i < 500; ++i) poll(&b, i, 0, 0, 0);
  poll(&b, 500, 0x10a2, 0x8b00, 0);
  assert(r1_battery_mv(&b, 500) == -1);
  poll(&b, 1000, 0xa88, 0x10, 0);
  assert(r1_battery_charger(&b, 1000) == 1);
  poll(&b, 1500, 0x10a2, 0x8b00, 0);
  assert(r1_battery_mv(&b, 1500) == -1); /* sticky boot conversion */
  poll(&b, 2000, 0xa88, 0x1f, 0);
  poll(&b, 2500, 0x10a2, 0x8c00, 0);
  assert(r1_battery_mv(&b, 2500) == 4050);
  assert(r1_battery_charger(&b, 2500) == 1);
  poll(&b, 3000, 0xa88, 0, 0);
  poll(&b, 3500, 0x10a2, 0x8c00, 0);
  assert(r1_battery_mv(&b, 3999) == 4050);
  assert(r1_battery_mv(&b, 4000) == -1); /* equal code cannot refresh */
  assert(r1_battery_charger(&b, 5499) == 0);
  assert(r1_battery_charger(&b, 5500) == -1);
  poll(&b, 6000, 0xa88, 0xffff, 0);
  assert(r1_battery_charger(&b, 6000) == -1);
  poll(&b, 6500, 0x10a2, 0x8b00, 0);
  assert(r1_battery_mv(&b, 6500) == -1); /* old baseline expired */
  poll(&b, 7000, 0xa88, 0x10, 0);
  poll(&b, 7500, 0x10a2, 0x8b01, 0);
  assert(r1_battery_mv(&b, 7500) == 3713);
  assert(r1_battery_charger(&b, 7499) == -1 && r1_battery_mv(&b, 7499) == -1);
  poll(&b, 2, 0, 0, 0);
  assert(r1_battery_charger(&b, 2) == -1 && r1_battery_mv(&b, 2) == -1);
  poll(&b, 501, 0, 0, 0);
  poll(&b, 502, 0xa88, 0, 0);
}

static void invalid(void) {
  const int bad[] = {0, 0x0b41, 0x8000, 0x8fff, 0xffff, 0x18abc};
  for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
    struct r1_battery b = {0};
    poll(&b, 0, 0xa88, 0, 0);
    poll(&b, 500, 0x10a2, 0x8b00, 0);
    poll(&b, 1000, 0xa88, 0, 0);
    poll(&b, 1500, 0x10a2, 0x8b40, 0);
    assert(r1_battery_mv(&b, 1500) > 0);
    poll(&b, 2000, 0xa88, 0, 0);
    poll(&b, 2500, 0x10a2, bad[i], 0);
    assert(r1_battery_mv(&b, 2500) == -1);
    poll(&b, 3000, 0xa88, 0, 0);
    poll(&b, 3500, 0x10a2, 0x8b41, 0);
    assert(r1_battery_mv(&b, 3500) == -1);
  }
}

static void errors(void) {
  struct r1_battery b = {0};
  poll(&b, 0, 0xa88, 0x10, 0);
  poll(&b, 500, 0x10a2, -2, -2);
  assert(r1_battery_charger(&b, 500) == -1);
  poll(&b, 999, 0, 0, 0);
  poll(&b, 1000, 0x10a2, 0x8b44, 0);
  poll(&b, 1500, 0xa88, 0x10, 0);
  poll(&b, 2000, 0x10a2, -1, -1);
  assert(r1_battery_charger(&b, 2000) == -1);
  poll(&b, 3000, 0, 0, -1);
  poll(&b, 0, 0, 0, -1);
  struct r1_battery late = {0};
  poll(&late, UINT64_MAX - 499, 0xa88, 0x10, 0);
  poll(&late, UINT64_MAX, 0, 0, 0);
  poll(&late, 0, 0, 0, 0);
  assert(r1_battery_charger(&late, 0) == -1);
  assert(r1_battery_poll(&late, 4, NULL) == -1);
  assert(r1_battery_poll(NULL, 4, sample) == -1);
}
#if defined(R1_SIDEKEY_TEST) && defined(R1_POWER_SAMPLES)
#include "sidekey.h"
/* Run the real WACS2 state machine against a strict command transcript. */
static const unsigned sequence[] = {
  0x0a, 0x24, 0xa88, 0x0a, 0x24, 0x0a, 0x24, 0x10a2,
  0x0a, 0x24, 0xa88, 0x0a, 0x24, 0x10a2, 0x0a, 0x24, 0xa88
};
static unsigned submitted, acknowledged, inflight, loads;
int connect_wrapper(void) { return 1; }
int keypad(void) { return 0xffff; }
uint32_t load_reg(unsigned off) {
  ++loads;
  if (off == 0x9c || off == 0xa0) return 1;
  assert(off == 0xc24);
  if (!inflight) return 0x400000;
  if (submitted == 17) return 0x480000; /* lost telemetry completion */
  unsigned data = inflight == 0x0a ? 0x5710 : inflight == 0x24 ? 2 :
                  inflight == 0xa88 ? 16 : submitted == 8 ? 0x8b00 : 0x8c00;
  return 0x460000 | data;
}
void store_reg(unsigned off, uint32_t word) {
  if (off == 0xc20) {
    assert(!inflight && submitted < sizeof sequence / sizeof sequence[0]);
    inflight = sequence[submitted++];
    assert(word == (inflight >> 1) << 16);
  } else {
    assert(off == 0xc28 && word == 1 && inflight && submitted < 17);
    ++acknowledged;
    inflight = 0;
  }
}
static void integrated(void) {
  const unsigned times[] = {0, 20, 500, 1000, 1500};
  for (unsigned i = 0; i < sizeof times / sizeof times[0]; ++i)
    assert(r1_key_event(times[i]) == R1_KEY_IDLE);
  assert(r1_battery_charger(r1_battery_state(), 1500) == 1);
  assert(r1_battery_mv(r1_battery_state(), 1500) == 4050);
  assert(r1_key_event(2000) == R1_KEY_FAULT);
  assert(submitted == 17 && acknowledged == 16 && inflight == 0xa88);
  unsigned before = loads;
  assert(r1_key_event(4000) == R1_KEY_FAULT && loads == before);
  assert(r1_battery_mv(r1_battery_state(), 2000) == -1);
}
#endif

int main(void) {
#if defined(R1_SIDEKEY_TEST) && defined(R1_POWER_SAMPLES)
  integrated();
#endif
  normal();
  invalid();
  errors();
}
