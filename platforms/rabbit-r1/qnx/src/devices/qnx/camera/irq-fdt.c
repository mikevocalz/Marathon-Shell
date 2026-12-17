#include "irq.h"
#include "capture.h"
#include <libfdt.h>

/* Only the captured root-level, untranslated register layout is supported. */
static const fdt32_t *cells(const void *tree, int node, const char *name, int n) {
  int len;
  const fdt32_t *p = fdt_getprop(tree, node, name, &len);
  return p && len == 4 * n ? p : NULL;
}

static int parent(const void *tree, int node) {
  const fdt32_t *p = cells(tree, node, "interrupt-parent", 1);
  return p ? fdt_node_offset_by_phandle(tree, fdt32_to_cpu(*p)) : -1;
}

static int controller(const void *tree, int node, const char *compat) {
  const fdt32_t *n = cells(tree, node, "#interrupt-cells", 1);
  return n && fdt32_to_cpu(*n) == 3 &&
         fdt_getprop(tree, node, "interrupt-controller", NULL) &&
         !fdt_node_check_compatible(tree, node, compat);
}

static int range(const fdt32_t *p, unsigned base, unsigned size) {
  return p && !p[0] && fdt32_to_cpu(p[1]) == base &&
         !p[2] && fdt32_to_cpu(p[3]) == size;
}

int r1_irq_verify_fdt(const void *tree, size_t bytes) {
  if (!tree || bytes < sizeof(struct fdt_header) || fdt_check_full(tree, bytes) ||
      fdt_address_cells(tree, 0) != 2 || fdt_size_cells(tree, 0) != 2) return -1;
  int cam = fdt_path_offset(tree, "/camsv1@1a050000");
  int pol = fdt_path_offset(tree, "/intpol-controller@10200a80");
  int gic = fdt_path_offset(tree, "/interrupt-controller@0c000000");
  if (cam < 0 || pol < 0 || gic < 0 || parent(tree, 0) != pol ||
      parent(tree, pol) != gic ||
      !controller(tree, pol, "mediatek,mt6577-sysirq") ||
      !controller(tree, gic, "arm,gic-v3") ||
      fdt_node_check_compatible(tree, cam, "mediatek,camsv1") ||
      fdt_getprop(tree, cam, "interrupts-extended", NULL) ||
      fdt_getprop(tree, cam, "interrupt-parent", NULL) ||
      !range(cells(tree, cam, "reg", 4), R1_CAMSV0, R1_CAM_PAGE) ||
      !range(cells(tree, pol, "reg", 4), 0x10200a80, 0x50) ||
      !range(cells(tree, gic, "reg", 12), 0x0c000000, 0x40000)) return -1;
  const fdt32_t *irq = cells(tree, cam, "interrupts", 3);
  return irq && !irq[0] && fdt32_to_cpu(irq[1]) == R1_IRQ_SPI &&
         fdt32_to_cpu(irq[2]) == 8 ? 0 : -1;
}
