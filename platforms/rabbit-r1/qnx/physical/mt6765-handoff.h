#ifndef R1_MT6765_HANDOFF_H
#define R1_MT6765_HANDOFF_H
#include <stdint.h>
#include <stddef.h>

/* R1 device tree: mmsys_config, disp_ovl0 and disp_ovl0_2l.
 * MT6765 ddp_reg_ovl.h, ddp_ovl.c and clk-mt6765-mm.c describe the
 * register offsets, 32-byte layer stride and active-low clock gates.
 * Only the QNX panel owner uses these, after its first nonblank post. */
enum {
  R1_MM = 0x14000000, R1_OVL = 0x1400b000, R1_OVL_2L = 0x1400c000,
  R1_CG = 0x100 / 4, R1_OVL_GATE = 1u << 7, R1_2L_GATE = 1u << 8,
  R1_EN = 0x00c / 4, R1_ROI = 0x020 / 4, R1_SRC = 0x02c / 4,
  R1_EXT = 0x324 / 4, R1_CTRL = 0x030 / 4, R1_SIZE = 0x038 / 4,
  R1_POS = 0x03c / 4, R1_PITCH = 0x044 / 4, R1_ADDR = 0xf40 / 4,
  R1_STRIDE = 0x20 / 4, R1_PANEL = (640u << 16) | 480u
};

struct r1_layer_plan {
  unsigned bank, mask;
  uint32_t enabled, address, pitch;
};

/* 2L can feed OVL0. Walk in back-to-front order. The only accepted
 * composition is our live BGRA frame followed by a single full-panel
 * plane entirely inside the remaining loader display allocation. */
static int r1_plan_layers(const volatile uint32_t *two, const volatile uint32_t *four,
                          uintptr_t base, struct r1_layer_plan *out) {
  const volatile uint32_t *banks[] = {two, four};
  unsigned layers = 0;
  for (unsigned b = 0; b < 2; ++b) {
    const volatile uint32_t *regs = banks[b];
    if (!regs || !(regs[R1_EN] & 1u)) continue;
    const uint32_t src = regs[R1_SRC];
    if ((regs[R1_EXT] & 7u) || (!b && (src & 12u))) return 0;
    if (!(src & 15u)) continue;
    if (regs[R1_ROI] != R1_PANEL) return 0;
    for (unsigned i = 0; i < (b ? 4u : 2u); ++i) {
      if (!(src & (1u << i))) continue;
      const volatile uint32_t *layer = regs + i * R1_STRIDE;
      uint32_t addr = layer[R1_ADDR], pitch = layer[R1_PITCH] & 0xffffu;
      if (layer[R1_SIZE] != R1_PANEL || layer[R1_POS] ||
          (layer[R1_CTRL] & (3u << 28))) return 0;
      if (layers == 0) {
        if (addr != base || pitch != 480u * 4u) return 0;
      } else {
        if (layers != 1 || addr < base + R1_SCANOUT_BYTES ||
            (addr & 3u) || (uint64_t)addr + 640u * pitch > base + 0x420000u)
          return 0;
        if (pitch != 960 && pitch != 1024 && pitch != 1440 &&
            pitch != 1536 && pitch != 1920 && pitch != 2048) return 0;
        *out = (struct r1_layer_plan){b, 1u << i, src, addr, pitch};
      }
      ++layers;
    }
  }
  return layers == 2;
}

static int r1_apply_layers(volatile uint32_t *two, volatile uint32_t *four,
                           uintptr_t base, const struct r1_layer_plan *plan) {
  struct r1_layer_plan now = {0};
  if (!r1_plan_layers(two, four, base, &now) || now.bank != plan->bank ||
      now.mask != plan->mask || now.enabled != plan->enabled ||
      now.address != plan->address || now.pitch != plan->pitch) return 0;
  volatile uint32_t *regs = now.bank ? four : two;
  if (regs[R1_SRC] != now.enabled) return 0;
  /* Leave all clocks, timing, framebuffer addresses, DMA and other
   * source bits alone. This setting lasts only for this display session. */
  regs[R1_SRC] = now.enabled & ~now.mask;
  return 1;
}

#ifdef R1_PHYSICAL
static volatile uint32_t *r1_map_display(uintptr_t address, int writable) {
  void *view = mmap_device_memory(NULL, 4096,
      PROT_READ | PROT_NOCACHE | (writable ? PROT_WRITE : 0), 0, address);
  return view == MAP_FAILED ? NULL : (volatile uint32_t *)view;
}

static int r1_take_display(uintptr_t base) {
  if (!panel_range(base)) return 0;
  volatile uint32_t *mm = r1_map_display(R1_MM, 0);
  if (!mm) return 0;
  uint32_t gates = mm[R1_CG] & (R1_OVL_GATE | R1_2L_GATE);
  volatile uint32_t *four = gates & R1_OVL_GATE ? NULL : r1_map_display(R1_OVL, 1);
  volatile uint32_t *two = gates & R1_2L_GATE ? NULL : r1_map_display(R1_OVL_2L, 1);
  struct r1_layer_plan plan = {0};
  int released = 0;
  if ((four || (gates & R1_OVL_GATE)) && (two || (gates & R1_2L_GATE)) &&
      r1_plan_layers(two, four, base, &plan)) {
    __asm__ volatile("dsb sy" ::: "memory");
    if ((mm[R1_CG] & (R1_OVL_GATE | R1_2L_GATE)) == gates)
      released = r1_apply_layers(two, four, base, &plan);
    __asm__ volatile("dsb sy" ::: "memory");
  }
  if (four) munmap_device_memory((void *)four, 4096);
  if (two) munmap_device_memory((void *)two, 4096);
  munmap_device_memory((void *)mm, 4096);
  return released;
}
#endif
#endif
