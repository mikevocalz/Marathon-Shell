#include "power.h"
#include <libfdt.h>
#include <string.h>

static uint32_t cell(const void *tree, int node, const char *name) {
  int len;
  const fdt32_t *value = fdt_getprop(tree, node, name, &len);
  return value && len == 4 ? fdt32_to_cpu(*value) : 0;
}

static int matches(const void *tree, int node, const char *key, const char *want) {
  int len;
  const char *value = fdt_getprop(tree, node, key, &len);
  return value && len == (int)strlen(want) + 1 && !memcmp(value, want, len);
}

static int provider(const void *tree, uint32_t id, const char *name, unsigned uv) {
  int node = fdt_node_offset_by_phandle(tree, id);
  if (node < 0 || !matches(tree, node, "regulator-name", name) ||
      !matches(tree, node, "status", "okay")) return 0;
  unsigned min = cell(tree, node, "regulator-min-microvolt");
  return min && min <= uv && uv <= cell(tree, node, "regulator-max-microvolt");
}

enum r1_power_result r1_power_rails_fdt(struct r1_power_rails *out,
                                        const void *tree, size_t bytes) {
  if (!out) return R1_POWER_INVALID;
  *out = (struct r1_power_rails){0};
  if (!tree || bytes < sizeof(struct fdt_header) || fdt_check_full(tree, bytes))
    return R1_POWER_INVALID;
  int cam = fdt_path_offset(tree, "/kd_camera_hw1@1a040000");
  if (cam < 0 || fdt_node_check_compatible(tree, cam, "mediatek,camera_hw") ||
      !matches(tree, cam, "status", "okay")) return R1_POWER_WIRING;
  uint32_t io = cell(tree, cam, "cam0_vcamio-supply");
  uint32_t d = cell(tree, cam, "cam0_vcamd-supply");
  uint32_t a = cell(tree, cam, "cam0_vcama-supply");
  if (a != d || io == d || !provider(tree, io, "vcamio", 1800000) ||
      !provider(tree, d, "vcamd", 1200000)) return R1_POWER_WIRING;
  *out = (struct r1_power_rails){io, d, io, d, a};
  return R1_POWER_OK;
}
