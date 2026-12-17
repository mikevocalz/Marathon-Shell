#include "receiver.h"
#include <assert.h>
#ifndef R1_CAMSV_MODEL
int main(void) {
  assert(r1_receiver_prepare(NULL) == R1_RX_DISABLED);
  assert(r1_receiver_start(NULL) == R1_RX_DISABLED);
  assert(r1_receiver_stop(NULL) == R1_RX_DISABLED);
}
#else
#include <libfdt.h>
#include <stdio.h>
#include <string.h>
static uint32_t top[8192], analog[6144];
#define T(o) top[(o)/4]
#define A(o) analog[(o)/4]
static struct r1_receiver rx;
static unsigned writes, delays, bad_delay, polls[2], ready[2];
static int trace, bad_reset, bad_lane, bad_trim;
static struct r1_rx_trim trim;

static void tree_test(const char *name) {
  uint64_t tree[512];
  assert(!fdt_create_empty_tree(tree, sizeof tree));
  assert(r1_receiver_trim_fdt(&trim, tree, sizeof tree) == R1_RX_TRIM);
  int node = fdt_add_subnode(tree, 0, name);
  assert(node > 0);
  /* Public r1metal unit fixture only. Never a board default. */
  uint8_t tag[804] = {[0] = 200, [0x1d0] = 0x30, [0x1d1] = 0xc6,
                      [0x1d3] = 0x53, [0x1d7] = 0x5b};
  for (int n = 0; n < 0x1d8; ++n) {
    assert(!fdt_setprop(tree, node, "atag,devinfo", tag, n));
    assert(r1_receiver_trim_fdt(&trim, tree, sizeof tree) == R1_RX_TRIM);
  }
  for (unsigned j = 0; j < 5; ++j) {
    uint8_t test[sizeof tag];
    memcpy(test, tag, sizeof tag);
    if (j < 2) test[0] = j ? 201 : 116;
    if (j == 2) memset(test + 0x1d0, 0, 4);
    if (j == 3) memset(test + 0x1d4, 255, 4);
    assert(!fdt_setprop(tree, node, "atag,devinfo", test, sizeof test));
    assert(r1_receiver_trim_fdt(&trim, tree, sizeof tree - 1) == R1_RX_ARGUMENT);
    assert(r1_receiver_trim_fdt(&trim, tree, sizeof tree) ==
           (j == 4 ? R1_RX_OK : R1_RX_TRIM));
    if (j != 4) assert(!trim.a && !trim.b);
  }
  assert(trim.a == 0x5300c630 && trim.b == 0x5b000000);
}
static void check(volatile uint32_t *r, unsigned off) {
  assert(!(off & 3));
  if (r == top) assert(off < sizeof top);
  else assert(r == analog && (off == 0x40 ||
              ((off >> 12 == 4 || off >> 12 == 5) && (off & 4095) <= 0xa8)));
}
uint32_t r1_rx_read(volatile uint32_t *r, unsigned off) {
  check(r, off);
  if (r == analog && (off & 4095) == 0x48 && (A(off-0x30) & 1)) {
    unsigned i = (off >> 12) - 4;
    if (++polls[i] >= ready[i]) return i ? 0x20 : 8;
  }
  return r[off/4];
}
void r1_rx_write(volatile uint32_t *r, unsigned off, uint32_t v) {
  check(r, off);
  if (trace) printf("%c %x %x\n", r == top ? 'T' : 'A', off, v);
  ++writes;
  if (bad_reset && r == analog && off == 0x40 && !v) return;
  if (bad_trim && r == analog && off == 0x4008) return;
  if (bad_lane && r == top && off == 0x4824) return;
  r[off/4] = v;
}
static int pause_us(void *ctx, unsigned us) {
  assert(ctx == &rx);
  if (trace) printf("P %u\n", us);
  if (delays == 0) assert(us == 100 && T(0x614) == 0x67);
  if (delays == 1) assert(us == 30 && (A(0x4000) & 12) == 8);
  if (delays == 2) assert(us == 1 && (A(0x5000) & 12) == 12);
  if (delays == 3) assert(us == 1 && A(0x5018) == 0x88518851);
  return ++delays == bad_delay;
}
static void boot(void) {
  memset(top, 0, sizeof top);
  memset(analog, 0, sizeof analog);
  T(8) = 0x43210;
  T(0x10) = 0x76543210;
  T(0x2d00) = 0x06df0080;
  T(0x4824) = 0xe4000000;
  T(0x4a00) = 0x86160;
  T(0x4a08) = 0x2000;
  T(0x4a20) = UINT32_MAX;
  T(0x4a74) = 1;
  T(0x4b20) = 0x1dff00;
  T(0x4b10) = 0xf1e;
  for (unsigned i = 0x4000; i <= 0x5000; i += 0x1000) {
    A(i) = A(i+0x80) = 2;
    A(i+8) = 0x10101010;
    A(i+12) = 0x1010;
    A(i+0x18) = 0x88508850;
    A(i+0x1c) = 0x8850;
    A(i+0xa8) = 7;
  }
  writes = delays = bad_delay = polls[0] = polls[1] = 0;
  bad_reset = bad_lane = bad_trim = 0;
  ready[0] = ready[1] = 1;
  rx = (struct r1_receiver){top, analog, sizeof top, sizeof analog,
                            R1_RX_TOP_PA, R1_RX_ANALOG_PA, trim, &rx, pause_us, 0};
}
static void stopped(void) {
  assert(!(T(0x24) >> 31) && !T(0x4200) && !T(0x4204) && !(T(0x4a00) & 31));
  assert(!A(0x40) && A(0x4000) == 2 && A(0x5000) == 2);
  assert(A(0x4008) == 0x10101010 && A(0x5018) == 0x88508850);
  unsigned n = writes;
  assert(!r1_receiver_stop(&rx) && n == writes);
  assert(r1_receiver_start(&rx) == R1_RX_STATE);
}
int main(void) {
  tree_test("chosen");
  tree_test("chosen@0");
  boot();
  assert(r1_receiver_start(&rx) == R1_RX_STATE);
  trace = 1;
  assert(!r1_receiver_prepare(&rx));
  assert(!r1_receiver_start(&rx));
  assert(r1_receiver_start(&rx) == R1_RX_STATE);
  assert(A(0x4000) == 0x1a4e && A(0x5000) == 0x124e);
  assert(A(0x4008) == 0x0c0c0c0c && A(0x400c) == 0xc0c);
  assert(A(0x5008) == 0x0c0c0b0b && A(0x500c) == 0x1010);
  assert(T(0x4a08) == 0x1500 && T(0x4a40) == 0x1b && T(0x4a74) == 3);
  assert(T(0x4a20) == 0xfffffffe && T(0x4a18) == 0x8000001a);
  assert(T(0x4b10) == 31 && T(0x4b20) == 0x1dff00);
  assert(!r1_receiver_stop(&rx));
  stopped();
  trace = 0;
  boot();
  rx.trim.b = 0;
  assert(r1_receiver_prepare(&rx) == R1_RX_TRIM && !writes);
  boot();
  rx.analog_phys = R1_RX_TOP_PA;
  assert(r1_receiver_prepare(&rx) == R1_RX_ARGUMENT && !writes);
  boot();
  --rx.top_bytes;
  assert(r1_receiver_prepare(&rx) == R1_RX_ARGUMENT && !writes);
  boot();
  rx.analog = top;
  assert(r1_receiver_prepare(&rx) == R1_RX_ARGUMENT && !writes);
  boot();
  A(0x4048) = 0x38;
  assert(r1_receiver_prepare(&rx) == R1_RX_BUSY && !writes);
  boot();
  T(0x10) ^= 1;
  assert(r1_receiver_prepare(&rx) == R1_RX_BUSY && !writes);
  for (unsigned i = 1; i <= 7; ++i) {
    boot();
    ready[0] = ready[1] = 2;
    bad_delay = i;
    int rc = r1_receiver_prepare(&rx);
    if (!rc) rc = r1_receiver_start(&rx);
    assert(rc == R1_RX_DELAY);
    stopped();
  }
  for (unsigned i = 0; i < 2; ++i) {
    boot();
    ready[i] = 102;
    assert(!r1_receiver_prepare(&rx));
    assert(r1_receiver_start(&rx) == (i ? R1_RX_CAL_B : R1_RX_CAL_A));
    assert(polls[i] == 101 && T(0x4824) == 0xe4000000);
    stopped();
  }
  boot();
  ready[0] = ready[1] = 101;
  assert(!r1_receiver_prepare(&rx) && !r1_receiver_start(&rx));
  assert(delays == 205 && !r1_receiver_stop(&rx));
  boot();
  bad_trim = 1;
  assert(!r1_receiver_prepare(&rx) && r1_receiver_start(&rx) == R1_RX_VERIFY);
  assert(!polls[0]);
  stopped();
  boot();
  bad_lane = 1;
  assert(!r1_receiver_prepare(&rx) && r1_receiver_start(&rx) == R1_RX_VERIFY);
  stopped();
  boot();
  bad_reset = 1;
  assert(!r1_receiver_prepare(&rx) && !r1_receiver_start(&rx));
  assert(r1_receiver_stop(&rx) == R1_RX_QUARANTINE);
  assert(r1_receiver_stop(&rx) == R1_RX_QUARANTINE);
}
#endif
