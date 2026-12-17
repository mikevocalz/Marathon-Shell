#include "amp-bus.h"
#include <libfdt.h>
#include <string.h>
static int cell(const void *t,int node,const char *name,unsigned want) {
    int n;
    const fdt32_t *v=fdt_getprop(t,node,name,&n);
    return v && n==4 && fdt32_to_cpu(*v)==want;
}
static int owned(void *ctx) {
    struct amp_bus *a=ctx;
    return a->holds_power(a->bus.ctx)==1;
}
static int read_id(void *ctx,uint8_t addr,uint8_t reg,uint8_t *v) {
    struct amp_bus *a=ctx;
    return addr!=0x58 || reg || !v || !owned(ctx) || r1_amp_i2c0(&a->bus,0,0,v);
}
static int write_byte(void *ctx,uint8_t addr,uint8_t reg,uint8_t value) {
    struct amp_bus *a=ctx;
    return addr!=0x58 || !owned(ctx) || r1_amp_i2c0(&a->bus,reg,value,NULL);
}
static int pause_us(void *ctx,unsigned us) {
    struct amp_bus *a=ctx;
    return !owned(ctx) || us!=2000 || a->delay(a->bus.ctx,us);
}
static void disable(void *ctx) {
    struct amp_bus *a=ctx;
    a->power_off(a->bus.ctx);
}
int r1_bind_amp(struct r1_amp *out,struct amp_bus *a,const void *t,size_t size) {
    if(!out || !a || !a->delay || !a->power_off || !a->holds_power ||
       !a->bus.ready || !a->bus.now_us || a->bus.retired || !a->bus.base ||
       ((uintptr_t)a->bus.base&4095) || a->bus.physical!=0x11007000 ||
       a->bus.bytes<4096 || !t || size<sizeof(struct fdt_header) || fdt_check_full(t,size)) return -1;
    int bus=fdt_path_offset(t,"/i2c0@11007000"),n;
    if(bus<0 || fdt_node_check_compatible(t,bus,"mediatek,i2c") ||
       !cell(t,bus,"id",0) || !cell(t,bus,"clock-frequency",400000) ||
       !fdt_getprop(t,bus,"mediatek,use-open-drain",NULL) ||
       fdt_getprop(t,bus,"ch_offset_default",NULL) || fdt_getprop(t,bus,"ch_offset_ccu",NULL)) return -1;
    const fdt32_t *r=fdt_getprop(t,bus,"reg",&n);
    if(!r || n!=32 || r[0] || r[2] || fdt32_to_cpu(r[1])!=a->bus.physical ||
       fdt32_to_cpu(r[3])!=4096) return -1;
    int node=fdt_subnode_offset(t,bus,"aw87xxx_pa@58");
    if(node<0 || fdt_node_check_compatible(t,node,"awinic,aw87xxx_pa") ||
       !cell(t,node,"reg",0x58) || !cell(t,node,"dev_index",0)) return -1;
    const char *status=fdt_getprop(t,node,"status",&n);
    if(!status || n!=5 || memcmp(status,"okay",5) || !owned(a) ||
       a->bus.ready(a->bus.ctx)!=1) return -1;
    *out=(struct r1_amp){a,owned,read_id,write_byte,pause_us,disable};
    return 0;
}
