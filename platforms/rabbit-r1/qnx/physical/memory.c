#include "board.h"
#include <libfdt.h>
#include <string.h>

struct span {
  uint64_t start, end;
};

static int make_span(uint64_t start, uint64_t size, struct span *out) {
  if (!size || size > UINT64_MAX - start)
    return 0;
  out->start = start;
  out->end = start + size;
  return 1;
}

static int overlaps(struct span a, struct span b) {
  return a.start < b.end && b.start < a.end;
}

int r1_check_layout(const struct r1_ifs_layout *ifs, uint64_t fdt_address,
                    uint64_t fdt_bytes, uint64_t ram_start, uint64_t ram_bytes) {
  struct span source, destination, tree, ram;
  if (!ifs || !fdt_address || (fdt_address & 7) ||
      ifs->addr_off > UINT64_MAX - ifs->image_paddr ||
      ifs->addr_off > UINT64_MAX - ifs->ram_paddr ||
      !make_span(ifs->addr_off + ifs->image_paddr, ifs->stored_size, &source) ||
      !make_span(ifs->addr_off + ifs->ram_paddr, ifs->ram_size, &destination) ||
      !make_span(fdt_address, fdt_bytes, &tree) ||
      !make_span(ram_start, ram_bytes, &ram))
    return 0;
  return destination.start >= ram.start && destination.end <= ram.end &&
         !overlaps(source, tree) && !overlaps(destination, tree);
}

static uint64_t cells(const fdt32_t *p, int count) {
  uint64_t value = fdt32_to_cpu(p[0]);
  if (count == 2)
    value = (value << 32) | fdt32_to_cpu(p[1]);
  return value;
}

static int active(const void *fdt, int node) {
  int len;
  const char *status = fdt_getprop(fdt, node, "status", &len);
  if (!status)
    return len == -FDT_ERR_NOTFOUND ? 1 : -1;
  if (len == 5 && memcmp(status, "okay", 5) == 0)
    return 1;
  if (len == 3 && memcmp(status, "ok", 3) == 0)
    return 1;
  if (len == 9 && memcmp(status, "disabled", 9) == 0)
    return 0;
  return -1; /* Unknown status must not silently discard a reservation. */
}

static int cell_count(const void *fdt, int node, const char *name) {
  int len;
  const fdt32_t *p = fdt_getprop(fdt, node, name, &len);
  if (!p || len != 4)
    return 0;
  uint32_t n = fdt32_to_cpu(*p);
  return (n == 1 || n == 2) ? (int)n : 0;
}

enum r1_span_result r1_check_span(const void *fdt, size_t fdt_bytes,
                                  uint64_t start, uint64_t size) {
  return r1_check_boot_span(fdt, fdt_bytes, start, size, NULL, 0);
}

enum r1_span_result r1_check_boot_span(const void *fdt, size_t fdt_bytes,
                                       uint64_t start, uint64_t size,
                                       const struct r1_ifs_layout *ifs,
                                       uint64_t fdt_address) {
  struct span wanted, banks[16], span, initrd = {0, 0};
  size_t nbanks = 0;
  if (!make_span(start, size, &wanted) || !fdt ||
      fdt_check_full(fdt, fdt_bytes))
    return R1_INVALID_TREE;
  if (fdt_node_check_compatible(fdt, 0, "mediatek,MT6765") &&
      fdt_node_check_compatible(fdt, 0, "mediatek,mt6765"))
    return R1_INVALID_TREE;

  int ac = cell_count(fdt, 0, "#address-cells"),
      sc = cell_count(fdt, 0, "#size-cells");
  if (!ac || !sc)
    return R1_INVALID_TREE;
  int stride = ac + sc;
  int chosen = fdt_path_offset(fdt, "/chosen");
  if (chosen >= 0) {
    if (fdt_getprop(fdt, chosen, "linux,usable-memory-range", NULL) ||
        fdt_getprop(fdt, chosen, "linux,elfcorehdr", NULL))
      return R1_INVALID_TREE;
    int lo_bytes, hi_bytes;
    const fdt32_t *lo = fdt_getprop(fdt, chosen, "linux,initrd-start", &lo_bytes);
    const fdt32_t *hi = fdt_getprop(fdt, chosen, "linux,initrd-end", &hi_bytes);
    if (lo || hi) {
      /* The R1 may use a single cell even on a two-cell memory bus.
       * Require an exact pair and an exclusive end. Never reclaim it. */
      if (!lo || !hi || lo_bytes != hi_bytes ||
          (lo_bytes != 4 && lo_bytes != 4 * ac))
        return R1_INVALID_TREE;
      initrd.start = cells(lo, lo_bytes / 4);
      initrd.end = cells(hi, hi_bytes / 4);
      if (initrd.start >= initrd.end)
        return R1_INVALID_TREE;
    }
  }

  int node, len, contained = 0, reserved_parents = 0;
  fdt_for_each_subnode(node, fdt, 0) {
    const char *name = fdt_get_name(fdt, node, NULL);
    if (!strcmp(name, "reserved-memory") ||
        !strncmp(name, "reserved-memory@", 16)) {
      if (++reserved_parents != 1 || strcmp(name, "reserved-memory"))
        return R1_INVALID_TREE;
    }
    const char *type = fdt_getprop(fdt, node, "device_type", &len);
    if (!type || len != 7 || memcmp(type, "memory", 7)) {
      if (!strcmp(name, "memory") || !strncmp(name, "memory@", 7))
        return R1_INVALID_TREE;
      continue;
    }
    int enabled = active(fdt, node);
    if (enabled < 0)
      return R1_INVALID_TREE;
    if (!enabled)
      continue;
    if (fdt_getprop(fdt, node, "linux,usable-memory", NULL))
      return R1_INVALID_TREE;
    const fdt32_t *reg = fdt_getprop(fdt, node, "reg", &len);
    if (!reg || len <= 0 || len % (4 * stride))
      return R1_INVALID_TREE;
    for (int i = 0; i < len / 4; i += stride) {
      if (!make_span(cells(reg + i, ac), cells(reg + i + ac, sc), &span) ||
          nbanks == sizeof(banks) / sizeof(*banks))
        return R1_INVALID_TREE;
      for (size_t j = 0; j < nbanks; ++j)
        if (overlaps(banks[j], span))
          return R1_INVALID_TREE;
      banks[nbanks++] = span;
      if (span.start <= wanted.start && wanted.end <= span.end)
        contained = 1;
    }
  }
  if (!nbanks)
    return R1_INVALID_TREE;
  int reserved_hit = 0, unresolved = 0;
  /* The stored image and live tree may be outside the QNX RAM window.
   * Protect them against fixed reservations even when no initrd exists. */
  struct span source = {0, 0}, live_tree = {0, 0};
  if (ifs && (ifs->addr_off > UINT64_MAX - ifs->image_paddr ||
              !make_span(ifs->addr_off + ifs->image_paddr, ifs->stored_size, &source) ||
              !make_span(fdt_address, fdt_bytes, &live_tree)))
    return R1_INVALID_TREE;
  if (initrd.end) {
    int in_bank = 0;
    for (size_t i = 0; i < nbanks; ++i)
      in_bank |= banks[i].start <= initrd.start && initrd.end <= banks[i].end;
    if (!in_bank)
      return R1_INVALID_TREE;
    reserved_hit = overlaps(wanted, initrd);
    if (ifs && (overlaps(source, initrd) || overlaps(live_tree, initrd)))
      return R1_INVALID_TREE;
  }
  int count = fdt_num_mem_rsv(fdt);
  uint64_t term_address, term_size;
  if (count < 0 || fdt_get_mem_rsv(fdt, count, &term_address, &term_size) ||
      term_address || term_size)
    return R1_INVALID_TREE;
  for (int i = 0; i < count; ++i) {
    uint64_t address, length;
    if (fdt_get_mem_rsv(fdt, i, &address, &length) ||
        !make_span(address, length, &span))
      return R1_INVALID_TREE;
    reserved_hit |= overlaps(wanted, span) ||
        (ifs && (overlaps(source, span) || overlaps(live_tree, span)));
  }
  int parent = fdt_path_offset(fdt, "/reserved-memory");
  /* Expect an identity mapping and the root's cell widths on this board. */
  if (parent < 0 || active(fdt, parent) != 1 ||
      cell_count(fdt, parent, "#address-cells") != ac ||
      cell_count(fdt, parent, "#size-cells") != sc ||
      !fdt_getprop(fdt, parent, "ranges", &len) || len != 0)
    return R1_INVALID_TREE;
  fdt_for_each_subnode(node, fdt, parent) {
    int enabled = active(fdt, node);
    if (enabled < 0)
      return R1_INVALID_TREE;
    if (!enabled)
      continue;
    const fdt32_t *reg = fdt_getprop(fdt, node, "reg", &len);
    if (!reg) {
      const fdt32_t *length = fdt_getprop(fdt, node, "size", &len);
      if (!length || len != sc * 4 || !cells(length, sc))
        return R1_INVALID_TREE;
      unresolved = 1;
      continue;
    }
    if (len <= 0 || len % (4 * stride))
      return R1_INVALID_TREE;
    for (int i = 0; i < len / 4; i += stride) {
      if (!make_span(cells(reg + i, ac), cells(reg + i + ac, sc), &span))
        return R1_INVALID_TREE;
      reserved_hit |= overlaps(wanted, span) ||
        (ifs && (overlaps(source, span) || overlaps(live_tree, span)));
    }
  }
  if (!contained)
    return R1_OUTSIDE_BANK;
  if (reserved_hit)
    return R1_FIXED_RESERVATION;
  return unresolved ? R1_UNPLACED_RESERVATION : R1_DT_CLEAR;
}
