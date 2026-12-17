#include "power.h"
#include <assert.h>
#include <libfdt.h>
#include <stdio.h>

int main(int argc, char **argv) {
  static uint64_t tree[65536];
  assert(argc == 2);
  FILE *f = fopen(argv[1], "rb");
  assert(f);
  size_t bytes = fread(tree, 1, sizeof tree, f);
  assert(feof(f) && !ferror(f) && fclose(f) == 0);
  struct r1_power_rails rails;
  assert(r1_power_rails_fdt(&rails, tree, bytes) == R1_POWER_OK);
  assert(rails.vcamd == 0x89 && rails.vcamio == 0x8a && rails.cam0_vcama == 0x89);
  assert(r1_power_rails_fdt(&rails, tree, fdt_totalsize(tree) - 1) == R1_POWER_INVALID);
  assert(!rails.vcamd && !rails.vcamio);
  int cam = fdt_path_offset(tree, "/kd_camera_hw1@1a040000");
  assert(!fdt_setprop_inplace_u32(tree, cam, "cam0_vcama-supply", 0x8a));
  assert(r1_power_rails_fdt(&rails, tree, bytes) == R1_POWER_WIRING);
  assert(!fdt_setprop_inplace_u32(tree, cam, "cam0_vcama-supply", 0x89));
  int d = fdt_node_offset_by_phandle(tree, 0x89);
  assert(!fdt_setprop_inplace_u32(tree, d, "regulator-min-microvolt", 1800000));
  assert(r1_power_rails_fdt(&rails, tree, bytes) == R1_POWER_WIRING);
  puts("PASS merged DTB, truncation, rail alias and voltage checks");
}
