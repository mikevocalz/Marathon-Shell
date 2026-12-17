#include "resources.h"
#include <libfdt.h>
#include <string.h>

static int enabled(const void *dt, int n, const char *compat) {
    if (n < 0 || fdt_node_check_compatible(dt,n,compat)) return 0;
    int bytes;
    const char *status=fdt_getprop(dt,n,"status",&bytes);
    return status ? bytes==5 && !memcmp(status,"okay",5) : bytes==-FDT_ERR_NOTFOUND;
}

static int pool(const void *dt, int owner, const char *path, const char *compat,
                uint64_t size, uint64_t *address) {
    int n=fdt_path_offset(dt,path), len;
    if (!enabled(dt,n,compat)) return -1;
    const fdt32_t *ref=fdt_getprop(dt,owner,"memory-region",&len);
    if (!ref || len!=4 || fdt_node_offset_by_phandle(dt,fdt32_ld(ref))!=n ||
        !fdt_getprop(dt,n,"no-map",&len) || len || fdt_getprop(dt,n,"reusable",NULL)) return -1;
    const fdt64_t *pair=fdt_getprop(dt,n,"reg",&len);
    if (!pair || len!=16 || fdt64_ld(pair+1)!=size) return -1;
    uint64_t base=fdt64_ld(pair);
    if (base<0x70000000 || base>0xc0000000-size || (base&0xffffff)) return -1;
    int parent=fdt_parent_offset(dt,n),other;
    if (parent<0 || fdt_address_cells(dt,parent)!=2 || fdt_size_cells(dt,parent)!=2 ||
        !fdt_getprop(dt,parent,"ranges",&len) || len) return -1;
    fdt_for_each_subnode(other,dt,parent) {
        if (other==n) continue;
        const fdt64_t *r=fdt_getprop(dt,other,"reg",&len);
        if (!r || len<=0 || len%16) return -1;
        for (int i=0;i<len/8;i+=2) {
            uint64_t start=fdt64_ld(r+i), bytes=fdt64_ld(r+i+1);
            if (!bytes || bytes>UINT64_MAX-start || (start<base+size && base<start+bytes)) return -1;
        }
    }
    int count=fdt_num_mem_rsv(dt);
    if (count<0) return -1;
    for (int i=0;i<count;++i) {
        uint64_t start,bytes;
        if (fdt_get_mem_rsv(dt,i,&start,&bytes) || !bytes || bytes>UINT64_MAX-start ||
            (start<base+size && base<start+bytes)) return -1;
    }
    *address=base;
    return 0;
}

int soc1_resources(const void *dt, size_t bytes, struct soc1_resources *out) {
    if (!out) return -1;
    *out=(struct soc1_resources){0};
    if (!dt || fdt_check_full(dt,bytes) || !enabled(dt,0,"mediatek,MT6765")) return -1;
    int bt=fdt_path_offset(dt,"/btif@1100c000"), conn=fdt_path_offset(dt,"/consys@18002000");
    int wifi=fdt_path_offset(dt,"/wifi@18000000"), len;
    if (!enabled(dt,bt,"mediatek,btif") || !enabled(dt,conn,"mediatek,mt6765-consys") ||
        !enabled(dt,wifi,"mediatek,wifi")) return -1;
    const fdt64_t *reg=fdt_getprop(dt,bt,"reg",&len);
    if (!reg || len!=48 || fdt64_ld(reg)!=0x1100c000 || fdt64_ld(reg+1)!=4096) return -1;
    reg=fdt_getprop(dt,wifi,"reg",&len);
    if (!reg || len!=16 || fdt64_ld(reg)!=0x18000000 || fdt64_ld(reg+1)!=0x100000) return -1;
    reg=fdt_getprop(dt,conn,"reg",&len);
    if (!reg || len<64 || len%16 || fdt64_ld(reg)!=0x18002000 || fdt64_ld(reg+1)!=4096 ||
        fdt64_ld(reg+4)!=0x10001000 || fdt64_ld(reg+5)!=4096) return -1;
    struct soc1_resources r={.btif=0x1100c000};
    if (pool(dt,conn,"/reserved-memory/consys-reserve-memory","mediatek,consys-reserve-memory",0x400000,&r.shared) ||
        pool(dt,wifi,"/reserved-memory/wifi-reserve-memory","shared-dma-pool",0x300000,&r.wifi)) return -1;
    r.emi_field=(r.shared>>24)&0xfff;
    r.peripheral_field=((0x10003000u>>24)&0xfff)<<16;
    *out=r;
    return 0;
}
