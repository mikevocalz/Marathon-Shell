#ifndef R1_PANEL_HANDOFF_H
#define R1_PANEL_HANDOFF_H
#include "console-plane.h"
#ifdef R1_PHYSICAL
#include "mt6765-handoff.h"
#endif

/* Called by the display worker once, after the first nonblank Screen copy.
 * The primary is mapped separately by map_panel() using the loader's checked
 * descriptor. The bootloader has already finished and QNX owns the panel. */
static int r1_panel_handoff(uintptr_t base) {
  _Static_assert(FB_BYTES == R1_SCANOUT_BYTES, "unexpected primary frame");
  if (!panel_range(base)) return -1;
#ifdef R1_PHYSICAL
  if (r1_take_display(base)) return 1;
#endif
  const uintptr_t tail = base + R1_SCANOUT_BYTES;
  void *read_view = mmap_device_memory(NULL, R1_AUX_BYTES,
      PROT_READ | PROT_NOCACHE, 0, tail);
  if (read_view == MAP_FAILED || !read_view) return -1;
  struct r1_console found = {0};
  int matched = r1_console_find(read_view, R1_AUX_BYTES, &found);
  if (munmap_device_memory(read_view, R1_AUX_BYTES)) return -1;
  if (!matched) return 0;

  size_t delta = found.offset % 4096;
  size_t length = r1_console_span(&found);
  size_t window = (delta + length + 4095) & ~(size_t)4095;
  uintptr_t page = tail + found.offset - delta;
  if (window > tail + R1_AUX_BYTES - page) return -1;
  void *write_view = mmap_device_memory(NULL, window,
      PROT_READ | PROT_WRITE | PROT_NOCACHE, 0, page);
  if (write_view == MAP_FAILED || !write_view) return -1;
  int released = r1_console_release((volatile uint8_t *)write_view + delta,
                                    length, &found);
  __asm__ volatile("dsb sy" ::: "memory");
  if (munmap_device_memory(write_view, window)) return -1;
  return released ? (int)(found.bytes * 8) : 0;
}
#endif
