/* A standalone, one-shot QNX process. Its only output is a RAM status line. */
#include "msdc.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#if defined(R1_VM_FIXTURE) == defined(R1_MSDC0_PHYSICAL)
#error Select exactly one diagnostic backend
#endif

#ifdef R1_VM_FIXTURE
struct r1_report r1_model(void);
#else
#if !defined(__QNXNTO__) || !defined(__aarch64__)
#error Physical MSDC0 is QNX ARM64 only
#endif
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
static int physical(struct r1_report *r, char *slot) {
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
  *slot = (char)(tag & 255);
  if (*slot != 'b')
    return 3;
  p = mmap_device_memory(NULL, 4096, PROT_READ | PROT_WRITE | PROT_NOCACHE, 0,
                         0x11230000);
  if (!p || p == MAP_FAILED)
    return 4;
  struct r1_bus bus = {p, reg_read, reg_write, now_us};
  r1_probe_msdc(&bus, r);
  munmap_device_memory(p, 4096);
  return 0;
}
#endif
int main(void) {
  struct r1_report r = {0};
  char slot = '?';
  int gate = 0;
#ifdef R1_VM_FIXTURE
  const char *label = "VM";
  r = r1_model();
#else
  const char *label = "eMMC";
  gate = physical(&r, &slot);
#endif
  FILE *f = fopen("/dev/shmem/r1-storage", "w");
  if (!f)
    return 1;
  if (gate)
    fprintf(f, "Host check %d", gate);
  else if (r.result == R1_LAYOUT && r.scan == R1_NO_DISK_ID)
    fprintf(f, "No ID  A %u/%u  B %u/%u", r.counters.tries[0],
            r.counters.successful[0], r.counters.tries[1], r.counters.successful[1]);
  else if (r.result == R1_LAYOUT && r.scan == R1_HEADER && r.header.reason) {
    fprintf(f, "GPT %c %s", r.header.copy, r.header.reason);
    if (r.header.entries < 10000 && !strcmp(r.header.reason, "count"))
      fprintf(f, " %u", (unsigned)r.header.entries);
  } else if (r.result != R1_OK)
    fprintf(f, "%s %c  E%u  G%u  N%u", label, slot, (unsigned)r.result,
            (unsigned)r.scan, r.reads);
  else {
    struct r1_slot a = r.record.slots[0], b = r.record.slots[1];
    fprintf(f, "%s %c  A %u/%u  B %u/%u", label, slot, a.tries, a.successful,
            b.tries, b.successful);
  }
  return fclose(f) != 0 || gate || r.result != R1_OK;
}
