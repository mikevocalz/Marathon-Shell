#include "internal.h"
/* A standalone, one-shot QNX process. Its only output is a RAM status line. */
#include "msdc.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

static uint32_t reg_read(void *p, unsigned offset) {
  uint32_t v = ((volatile uint32_t *)p)[offset / 4];
  __asm__ volatile("dmb osh" ::: "memory");
  return v;
}
static void reg_write(void *p, unsigned offset, uint32_t value) {
  __asm__ volatile("dmb osh" ::: "memory");
  ((volatile uint32_t *)p)[offset / 4] = value;
  __asm__ volatile("dsb osh" ::: "memory");
}
static uint64_t now_us(void *p) {
  (void)p;
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t))
    return UINT64_MAX;
  return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
int internal_board(struct internal *d) {
  char slot;
  /* Private handoff page, after the existing panel pair. The board loader
   * only emits the tag after matching the live device tree. */
  void *p =
      mmap_device_memory(NULL, 4096, PROT_READ | PROT_NOCACHE, 0, 0x400b0000);
  if (!p || p == MAP_FAILED)
    return 1;
  volatile const uint64_t *desc = p;
  uint64_t tag = desc[2], inverse = desc[3];
  munmap_device_memory(p, 4096);
  if ((tag >> 8) != 0x52314d53444330ULL || inverse != ~tag)
    return 2;
  slot = (char)(tag & 255);
  if (slot != 'b')
    return 3;
  p = mmap_device_memory(NULL, 4096, PROT_READ | PROT_WRITE | PROT_NOCACHE, 0,
                         0x11230000);
  if (!p || p == MAP_FAILED)
    return 4;
  struct r1_bus bus = {p, reg_read, reg_write, now_us};
  if(internal_open(d,&bus)) return 0;
  munmap_device_memory(p,4096);
  return 5;
}
