#include "domain.h"
#include <libfdt.h>
/* MT6765 conninfra. Validate the extra banks by index before accessing
 * anything. The bus owner must keep these clocks on across each operation. */
enum { HIF=0x18007000, IP=0x180b1010, HW=0x18002000, FW=0x18002004,
       EMI=0x10001380, PERI=0x10001388 };
static int held(struct soc1_domain *d) {return d->held_in_reset(d->ctx)==1;}
static int read_reg(struct soc1_domain *d,uint32_t address,uint32_t *v) {
    return !held(d) || d->read32(d->ctx,address,v) || *v==UINT32_MAX;
}
static int write_reg(struct soc1_domain *d,uint32_t address,uint32_t v) {
    return !held(d) || d->write32(d->ctx,address,v);
}
static int remap(struct soc1_domain *d,uint32_t addr,uint32_t before,
                 uint32_t mask,uint32_t field) {
    uint32_t actual;
    uint32_t want=(before&~mask)|field;
    if(read_reg(d,addr,&actual) || actual!=before) return -1;
    if(want!=before && write_reg(d,addr,want)) return -1;
    return read_reg(d,addr,&actual) || actual!=want;
}
int soc1_domain_prepare(struct soc1_domain *d,const void *tree,size_t bytes) {
    struct soc1_resources r;
    if(!d || d->ready || d->retired || !d->held_in_reset || !d->protected_pool ||
       !d->read32 || !d->write32 || !d->delay_us || !tree ||
       bytes<sizeof(struct fdt_header) || soc1_resources(tree,bytes,&r)) return -1;
    int node=fdt_path_offset(tree,"/consys@18002000"),n;
    const fdt64_t *reg=fdt_getprop(tree,node,"reg",&n);
    if(!reg || n<144 || fdt64_ld(reg+2)!=0x10007000 || fdt64_ld(reg+3)!=0x100 ||
        fdt64_ld(reg+16)!=0x180c1000 || fdt64_ld(reg+17)!=4096 || fdt64_ld(reg+8)!=HIF || fdt64_ld(reg+9)!=4096 ||
       fdt64_ld(reg+10)!=IP-16 || fdt64_ld(reg+11)!=4096 ||
       !held(d) || d->protected_pool(d->ctx,r.shared,0x400000)!=1 ||
       d->protected_pool(d->ctx,r.wifi,0x300000)!=1) return -1;
    uint32_t v,emi,peri;
    d->retired=1;
    if(write_reg(d,HIF,0x30000) || d->delay_us(d->ctx,1000) ||
       read_reg(d,HIF,&v) || (v&0x70000)!=0x30000) return -1;
    unsigned attempt=0;
    while(attempt++<10) {
        if(read_reg(d,IP,&v)) return -1;
        if(v==0x10020300) break;
        if(attempt==10 || d->delay_us(d->ctx,20000)) return -1;
    }
    if(read_reg(d,HW,&v) || (v&0xffff)!=0x8a00 ||
       read_reg(d,FW,&v) || (v&0xffff)!=0x8a00 ||
       read_reg(d,EMI,&emi) || read_reg(d,PERI,&peri) ||
       ((emi&0xfff) && (emi&0xfff)!=r.emi_field) ||
       ((peri&0xfff0000) && (peri&0xfff0000)!=r.peripheral_field) ||
       remap(d,EMI,emi,0xfff,r.emi_field) ||
       remap(d,PERI,peri,0xfff0000,r.peripheral_field) || !held(d)) return -1;
    d->resources=r; d->ready=1;d->retired=0;
    return 0;
}

/* mt6765.c polling_consys_chipid(), mt6765.h. The address at 0x180c1204
 * belongs to the ninth consys bank, checked in soc1_domain_prepare. */
static int rom_field(struct soc1_domain *d,uint32_t addr,uint32_t mask,uint32_t field) {
    uint32_t before;
    return read_reg(d,addr,&before) || remap(d,addr,before,mask,field);
}
/* MT6765 consys_hw_reset_bit_set(false). The owner serializes RGU
 * accesses with all other reset clients until readback completes. */
static int release_mcu(struct soc1_domain *d,uint64_t (*now)(void *),uint64_t end) {
    const uint32_t addr=0x10007018, reset=1u<<12, payload=0xffffffu;
    uint32_t before,check;
    if(read_reg(d,addr,&before) || !(before&reset) ||
       d->protected_pool(d->ctx,d->resources.shared,0x400000)!=1 ||
       d->protected_pool(d->ctx,d->resources.wifi,0x300000)!=1 ||
       read_reg(d,addr,&check) || check!=before || now(d->ctx)>=end) return -1;
    /* The high byte is the write key. Never echo it from the read. */
    uint32_t desired=before & payload & ~reset;
    return write_reg(d,addr,0x88000000u|desired) ||
           d->read32(d->ctx,addr,&check) || (check&payload)!=desired ||
           d->held_in_reset(d->ctx)!=0 || now(d->ctx)>=end;
}
int soc1_domain_start_mcu(struct soc1_domain *d,uint64_t (*now)(void *),uint64_t end) {
    if(!d || !d->ready || d->retired || !d->held_in_reset ||
       !d->read32 || !d->write32 || !now || !d->delay_us || !d->protected_pool ||
       now(d->ctx)>=end) return -1;
    if(rom_field(d,0x18002114,0xffff,0x17) ||
       rom_field(d,0x180c1204,1,0) ||
       rom_field(d,0x18002150,0x208001,0x208001) || release_mcu(d,now,end)) {
        d->retired=1;
        d->ready=0;
        return -1;
    }
    for(unsigned attempt=0;attempt<=10;attempt++) {
        uint32_t value;
        if(now(d->ctx)>=end || d->held_in_reset(d->ctx)!=0 ||
           d->protected_pool(d->ctx,d->resources.shared,0x400000)!=1 ||
           d->read32(d->ctx,0x18002600,&value) || value==UINT32_MAX) break;
        if(value==0x1d1e && now(d->ctx)<end) return 0;
        if(attempt==10 || d->delay_us(d->ctx,20000)) break;
    }
    d->retired=1;
    d->ready=0;
    return -1;
}
