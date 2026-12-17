#include "irq.h"
#include "capture.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>

static struct r1_cam_irq q;
static uint32_t bits;
#ifndef R1_CAMSV_IRQ_MODEL
int main(void) {
  bits = 9;
  assert(r1_irq_open(&q, NULL) < 0);
  assert(r1_irq_wait(&q, 0, 0, &bits) < 0 && !bits);
  assert(r1_irq_fence(&q) < 0 && !r1_irq_close(&q));
  puts("PASS disabled IRQ");
}
#else
#include <libfdt.h>
#include <stdlib.h>
enum { DONE = R1_IRQ_DONE, VS = R1_IRQ_VSYNC, SOF = 128,
       EN = 0x18/4, ST = 0x1c/4, VF = 0x504/4, MS = 1000000 };
static uint32_t cam[1024], pol[20], gic[1024];
static struct r1_irq_route route = {
    NULL, 0, 275, 0x1a050000, cam, pol, gic, sizeof cam, sizeof pol, sizeof gic};
static uint64_t now, deadline;
static int denied, detach_fail, attached, storm;
static unsigned reads, calls;
struct wake { int rc, unmask; unsigned elapsed, word; };
static struct wake events[8];

uint32_t r1_irq_read(volatile const uint32_t *base, unsigned off) {
  if (base == pol) { assert(off == 0x1c); return pol[7]; }
  if (base == gic) { assert(off == 0xc44); return gic[0xc44/4]; }
  assert(base == cam && (off == 0x18 || off == 0x504 || off == 0x1c));
  uint32_t v = cam[off/4];
  if (off == 0x1c) { assert(attached); cam[ST] = 0; ++reads; }
  return v;
}
int r1_irq_attach(unsigned vector) {
  assert(vector == 275 && !attached);
  if (denied) return -1;
  attached = 1;
  return 0; /* zero is a valid interrupt ID */
}
int r1_irq_detach(int id) {
  assert(attached && id == 0);
  if (detach_fail) return -1;
  attached = 0;
  return 0;
}
uint64_t r1_irq_now(void) { return now; }
int r1_irq_block(int masked, uint64_t until) {
  assert(attached && deadline == until && now < until);
  if (storm) { assert(++calls < 1000); return EINTR; }
  assert(calls < 8);
  struct wake e = events[calls++];
  assert(e.unmask == masked);
  now += e.elapsed;
  cam[ST] |= e.word;
  return e.rc;
}
static void start(void) {
  assert(!attached);
  now = UINT64_C(5000000000);
  cam[EN] = cam[VF] = cam[ST] = reads = calls = 0;
  assert(!r1_irq_open(&q, &route));
  assert(r1_irq_open(&q, &route) < 0);
  cam[EN] = 0x1304b1;
  cam[ST] = VS | DONE;
  assert(!r1_irq_wait(&q, 0, 0, &bits) && !bits && reads == 1 && !cam[ST]);
  cam[VF] = 1;
}
static int wait_for(unsigned mask, unsigned ms) {
  calls = 0;
  deadline = now + ms * (uint64_t)MS;
  return r1_irq_wait(&q, mask, ms, &bits);
}
static void close_irq(void) {
  cam[EN] = cam[VF] = 0;
  assert(!r1_irq_close(&q) && !attached);
  assert(!r1_irq_close(&q) && r1_irq_wait(&q, DONE, 1, &bits) < 0);
}
static void routes(void) {
  pol[7] = 1u << 19;
  struct r1_irq_route bad = route;
  bad.vector = 243;
  assert(r1_irq_open(&q, &bad) < 0);
  bad = route;
  bad.camsv_phys += 4096;
  assert(r1_irq_open(&q, &bad) < 0);
  bad = route;
  bad.gicd_bytes = 0xc44;
  assert(r1_irq_open(&q, &bad) < 0);
  pol[7] = 0;
  assert(r1_irq_open(&q, &route) < 0);
  pol[7] = 1u << 19;
  gic[0xc44/4] = 128;
  assert(r1_irq_open(&q, &route) < 0);
  gic[0xc44/4] = 0;
  cam[EN] = 1;
  assert(r1_irq_open(&q, &route) < 0);
  cam[EN] = 0;
  denied = 1;
  assert(r1_irq_open(&q, &route) < 0 && !attached && !reads);
  denied = 0;
}
int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0);
  rewind(file);
  void *tree = malloc(size);
  assert(tree && fread(tree, 1, size, file) == (size_t)size && !fclose(file));
  route.tree = tree;
  route.tree_bytes = size;
  assert(r1_irq_verify_fdt(tree, size - 1) < 0);
  assert(!r1_irq_verify_fdt(tree, size));
  int cam0 = fdt_path_offset(tree, "/camsv1@1a050000");
  fdt32_t *irq = fdt_getprop_w(tree, cam0, "interrupts", NULL);
  assert(irq);
  for (int i = 0; i < 3; ++i) {
    irq[i] ^= cpu_to_fdt32(1);
    assert(r1_irq_verify_fdt(tree, size) < 0);
    irq[i] ^= cpu_to_fdt32(1);
  }
  struct r1_cam_owner owner = {.ctx = &q, .irq = r1_irq_wait};
  routes();
  start();
  struct r1_cam_irq copy = q;
  assert(r1_irq_wait(&copy, DONE, 1, &bits) < 0 && r1_irq_close(&copy) < 0);
  events[0] = (struct wake){EINTR,1,MS,0};
  events[1] = (struct wake){0,0,MS,0};
  events[2] = (struct wake){0,1,MS,SOF | VS};
  events[3] = (struct wake){0,1,MS,DONE};
  deadline = now + 400 * MS;
  assert(!owner.irq(owner.ctx, DONE, 400, &bits));
  assert(bits == (SOF | VS | DONE) && calls == 4 && reads == 4);
  cam[VF] = 0;
  cam[ST] = VS; /* stale */
  events[0] = (struct wake){0,1,MS,VS};
  assert(!wait_for(VS, 2) && calls == 1 && bits == VS && reads == 6);
  cam[EN] = 0;
  assert(r1_irq_fence(&q) < 0); /* missing pre-reset check */
  assert(!r1_irq_before_reset(&q));
  assert(!r1_irq_fence(&q) && r1_irq_wait(&q, VS, 1, &bits) < 0);
  detach_fail = 1;
  assert(r1_irq_close(&q) < 0 && attached && q.regs);
  detach_fail = 0;
  close_irq();

  start();
  events[0] = (struct wake){0,1,MS,SOF};
  events[1] = (struct wake){0,1,MS,DONE};
  assert(wait_for(DONE, 2) == 1 && calls == 2 && !bits); /* exactly at deadline */
  close_irq();
  start();
  events[0] = (struct wake){ETIMEDOUT,1,MS,0};
  assert(wait_for(DONE, 1) == 1);
  cam[VF] = 0;
  events[0] = (struct wake){0,0,MS,VS};
  assert(!wait_for(VS, 400) && bits == VS);
  cam[EN] = 0;
  assert(r1_irq_fence(&q) < 0);
  close_irq();
  start();
  events[0] = (struct wake){0,1,400 * MS - 1,DONE};
  assert(!wait_for(DONE, 400) && bits == DONE);
  close_irq();
  start();
  assert(wait_for(DONE, 0) < 0 && !calls);
  close_irq();
  start();
  assert(r1_irq_close(&q) < 0 && attached);
  close_irq();
  start();
  cam[EN] |= 1u << 31;
  assert(wait_for(DONE, 1) < 0 && !calls);
  close_irq();
  start();
  assert(wait_for(VS, 1) < 0 && !calls);
  close_irq();
  start();
  events[0] = (struct wake){0,1,1,UINT32_MAX};
  assert(wait_for(DONE, 1) < 0);
  close_irq();
  start();
  storm = 1;
  assert(wait_for(DONE, 400) < 0 && calls == 256);
  storm = 0;
  close_irq();
  start();
  now = UINT64_MAX - 10;
  assert(wait_for(DONE, 1) < 0 && !calls);
  close_irq();
  start();
  assert(wait_for(DONE, 401) < 0 && !calls);
  close_irq();
  start();
  events[0] = (struct wake){EIO,1,0,0};
  assert(wait_for(DONE, 1) < 0 && !q.errors);
  close_irq();
  for (unsigned e = 1; e <= 0x20000; e <<= 1) {
    if (!(e & R1_IRQ_ERRORS)) continue;
    start();
    events[0] = (struct wake){0,1,1,DONE | e};
    assert(!wait_for(DONE, 1) && bits == (DONE | e));
    cam[VF] = 0;
    events[0] = (struct wake){0,1,1,VS};
    assert(!wait_for(VS, 1) && bits == (VS | e));
    cam[EN] = 0;
    assert(r1_irq_fence(&q) < 0);
    close_irq();
  }
  start();
  cam[VF] = cam[EN] = 0;
  cam[ST] = 0x10000;
  assert(r1_irq_before_reset(&q) < 0);
  assert(r1_irq_fence(&q) < 0 && q.errors == 0x10000);
  close_irq();
  assert(!r1_irq_open(&q, &route));
  cam[EN] = 0x1304b1;
  cam[ST] = DONE | 0x10;
  assert(!r1_irq_wait(&q, 0, 0, &bits) && bits == 0x10);
  close_irq();
  free(tree);
  puts("PASS CAMSV0 route, event accumulation, deadlines, late faults and teardown");
}
#endif
