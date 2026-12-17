struct request {
  char name[48];
  uint64_t size, alignment, end;
};
static const struct request requests[] = {
  {"reserve-memory-sspm_share", 0x510000, 0x10000, 0xa0000000},
  {"reserve-memory-scp_share", 0x300000, 0x1000000, 0x90000000},
  {"consys-reserve-memory", 0x400000, 0x1000000, 0xc0000000},
  {"wifi-reserve-memory", 0x300000, 0x1000000, 0xc0000000},
  {"ssmr-reserved-cma_memory", 0x14000000, 0x1000000, 0x140000000ULL},
  {"ion-carveout-heap", 0x5000, 0x1000, 0xd0000000}
};
#define scratch ((void*)0x400c0000UL)

static int child(const char *name) {
  int parent = fdt_path_offset(scratch, "/reserved-memory");
  if (parent < 0) return -1;
  int n = fdt_subnode_offset(scratch, parent, name);
  return n >= 0 && !strcmp(fdt_get_name(scratch, n, NULL), name) ? n : -1;
}

static int matches(int n, const char *key, uint64_t a, uint64_t b) {
  int len;
  const fdt64_t *p = fdt_getprop(scratch, n, key, &len);
  return p && len == (b ? 16 : 8) && fdt64_ld(p) == a &&
         (!b || fdt64_ld(p + 1) == b);
}

static int clear(uint64_t start, uint64_t bytes) {
  return r1_check_span(scratch, fdt_totalsize(scratch), start, bytes) == R1_DT_CLEAR;
}

static int model(void *src,const struct placement *chosen) {
  int memory = fdt_path_offset(scratch, "/memory");
  if (memory < 0 || fdt_address_cells(scratch, 0) != 2 ||
      fdt_size_cells(scratch, 0) != 2 ||
      !matches(memory, "reg", 0x40000000, 0x100000000ULL))
    return 0;
  int zone = child("zone-movable-cma-memory");
  if (zone < 0 || fdt_first_property_offset(scratch, zone) != -FDT_ERR_NOTFOUND ||
      fdt_first_subnode(scratch, zone) != -FDT_ERR_NOTFOUND ||
      fdt_del_node(scratch, zone))
    return 0;
  /* Match the observed six requests exactly before isolating the fixed map.
   * Rabbit's generic allocator looks up alloc-ranges. The singular hint on
   * SSMR is narrower than the request. Preserve its bytes for comparison. */
  for (size_t i = 0; i < sizeof(requests)/sizeof(requests[0]); ++i) {
    const struct request *r = &requests[i];
    int n = child(r->name);
    if (n < 0 || fdt_getprop(scratch, n, "reg", NULL) ||
        fdt_first_subnode(scratch, n) != -FDT_ERR_NOTFOUND ||
        !matches(n, "size", r->size, 0) ||
        !matches(n, "alignment", r->alignment, 0))
      return 0;
    int len;
    const char *status = fdt_getprop(scratch, n, "status", &len);
    if (status && (len != 5 || memcmp(status, "okay", 5))) return 0;
    if (!strcmp(r->name, "ssmr-reserved-cma_memory")) {
      if (fdt_getprop(scratch, n, "alloc-ranges", NULL) ||
          !matches(n, "alloc-range", 0xc0000000, 0x10000000))
        return 0;
    } else {
      uint64_t lo = r->end == 0xd0000000 ? 0xc0000000 : 0x40000000;
      if (fdt_getprop(scratch, n, "alloc-range", NULL) ||
          !matches(n, "alloc-ranges", lo, r->end - lo))
        return 0;
    }
    int original=fdt_subnode_offset(src,fdt_path_offset(src,"/reserved-memory"),r->name);
    uint64_t pos=0;
    for(int j=0;j<6;j++)if(chosen[j].node==original)pos=chosen[j].pos;
    if(pos<0x47a80000 || pos>r->end-r->size || (pos&(r->alignment-1)))return 0;
    fdt64_t reg[]={cpu_to_fdt64(pos),cpu_to_fdt64(r->size)};
    if(fdt_setprop(scratch,n,"reg",reg,sizeof(reg)))return 0;
  }
  band((void*)FB_BASE,1,"CHECK RAM",0xff804329);
  return clear(0x40080000, 0x6800000) && clear(0x47880000, 0x200000);
}
