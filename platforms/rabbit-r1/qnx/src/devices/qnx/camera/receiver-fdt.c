#include "receiver.h"
#include <libfdt.h>

/* MediaTek tag bytes are native little endian, unlike flattened DT cells. */
static uint32_t le32(const uint8_t *p) {
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int r1_receiver_trim_fdt(struct r1_rx_trim *out, const void *tree, size_t bytes) {
  if (!out) return R1_RX_ARGUMENT;
  *out = (struct r1_rx_trim){0, 0};
  if (!tree || bytes < sizeof(struct fdt_header) || fdt_check_full(tree, bytes))
    return R1_RX_ARGUMENT;
  int node = fdt_path_offset(tree, "/chosen");
  if (node < 0) node = fdt_path_offset(tree, "/chosen@0");
  if (node < 0) return R1_RX_TRIM;
  int len;
  const uint8_t *tag = fdt_getprop(tree, node, "atag,devinfo", &len);
  if (!tag || len < 0x1d8 || (len & 3)) return R1_RX_TRIM;
  /* Rabbit devinfo_tag starts with the number of following u32 words. */
  uint32_t words = le32(tag);
  if (words < 0x1d4 / 4 || words > (uint32_t)len / 4 - 1) return R1_RX_TRIM;
  uint32_t a = le32(tag + 0x1d0), b = le32(tag + 0x1d4);
  if (!a || !b || a == UINT32_MAX || b == UINT32_MAX) return R1_RX_TRIM;
  *out = (struct r1_rx_trim){a, b};
  return R1_RX_OK;
}
