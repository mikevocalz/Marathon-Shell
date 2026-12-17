#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../physical/console-plane.h"
#include "../physical/mt6765-handoff.h"

enum { BASE = 0x7efe0000, FRAME = 480 * 640 * 4 };
static uint32_t bank[2][1024], before[2][1024];
static void plane(unsigned b, unsigned n, unsigned base, unsigned pitch) {
  uint32_t *r = bank[b];
  r[R1_EN] = 1;
  r[R1_ROI] = R1_PANEL;
  r[R1_SRC] |= 1u << n;
  r += n * R1_STRIDE;
  r[R1_SIZE] = R1_PANEL;
  r[R1_ADDR] = base;
  r[R1_PITCH] = pitch | (1u << 28);
}
static void reject(unsigned index, unsigned value, struct r1_layer_plan *plan) {
  uint32_t old = bank[1][index];
  bank[1][index] = value;
  memcpy(before, bank, sizeof bank);
  assert(!r1_apply_layers(bank[0], bank[1], BASE, plan));
  assert(!memcmp(before, bank, sizeof bank));
  bank[1][index] = old;
}
int main(void) {
  struct r1_layer_plan plan = {0};
  assert(!r1_plan_layers(NULL, NULL, BASE, &plan));
  for (unsigned primary = 0; primary < 6; ++primary) {
    for (unsigned overlay = primary + 1; overlay < 6; ++overlay) {
      for (unsigned pitch = 960; pitch <= 1920; pitch += 480) {
        unsigned b = overlay >= 2, i = overlay - 2 * b;
        memset(bank, 0, sizeof bank);
        plane(primary >= 2, primary < 2 ? primary : primary - 2, BASE, 1920);
        assert(!r1_plan_layers(bank[0], bank[1], BASE, &plan));
        plane(b, i, BASE + FRAME, pitch);
        bank[b][R1_SRC] |= 1u << 4;
        assert(r1_plan_layers(bank[0], bank[1], BASE, &plan));
        assert(plan.mask == (1u << i) && plan.bank == b);
        memcpy(before, bank, sizeof bank);
        before[b][R1_SRC] &= ~(1u << i);
        assert(r1_apply_layers(bank[0], bank[1], BASE, &plan));
        assert(!memcmp(bank, before, sizeof bank));
        assert(!r1_apply_layers(bank[0], bank[1], BASE, &plan));
      }
    }
  }
  memset(bank, 0, sizeof bank);
  plane(1, 0, BASE, 1920);
  plane(1, 3, BASE + FRAME * 3, 960);
  assert(r1_plan_layers(NULL, bank[1], BASE, &plan));
  unsigned l = 3 * R1_STRIDE;
  reject(R1_EN, 0, &plan);
  reject(R1_SRC, 13, &plan);
  reject(R1_SRC, 1, &plan);
  reject(R1_EXT, 1, &plan);
  reject(R1_ROI, 0, &plan);
  reject(R1_ADDR, BASE + 4096, &plan);
  reject(R1_PITCH, 960, &plan);
  reject(R1_POS, 12, &plan);
  reject(l + R1_ADDR, BASE, &plan);
  reject(l + R1_ADDR, BASE + FRAME - 4, &plan);
  reject(l + R1_ADDR, BASE + 0x420000 - 4, &plan);
  reject(l + R1_ADDR, 0xfffffffc, &plan);
  reject(l + R1_ADDR, BASE + FRAME * 2, &plan);
  reject(l + R1_CTRL, 1u << 28, &plan);
  reject(l + R1_PITCH, 32, &plan);
  reject(l + R1_SIZE, 0, &plan);
  reject(l + R1_POS, 1, &plan);
  puts("PASS MT6765 display handoff: 45 valid layer pairs, 17 rejected changes, "
       "one source bit changed, repeated calls left all other registers intact");
}
