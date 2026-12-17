#include "resources.h"
#include <libfdt.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static _Alignas(8) unsigned char original[262144], dt[262144];
static struct soc1_resources out;
static void deny(void) {
    assert(soc1_resources(dt,sizeof dt,&out)<0);
    assert(!out.shared && !out.wifi && !out.btif && !out.emi_field);
}
static int reset(const char *path) {
    assert(!fdt_open_into(original,dt,sizeof dt));
    int n=fdt_path_offset(dt,path);
    assert(n>=0);
    return n;
}
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *file=fopen(argv[1],"rb");
    assert(file);
    size_t bytes=fread(original,1,sizeof original,file);
    fclose(file);
    assert(!soc1_resources(original,bytes,&out));
    assert(out.shared==0xbf000000 && out.wifi==0xbe000000 && out.emi_field==0xbf);
    assert(out.btif==0x1100c000 && out.peripheral_field==0x100000);
    assert(soc1_resources(original,bytes-1,&out)<0);
    const char *name="/reserved-memory/consys-reserve-memory";
    int n=reset(name);
    assert(!fdt_delprop(dt,n,"reg")); deny();
    n=reset(name); assert(!fdt_delprop(dt,n,"no-map")); deny();
    n=reset("/wifi@18000000"); assert(!fdt_setprop_u32(dt,n,"memory-region",0x4c)); deny();
    n=reset("/btif@1100c000"); assert(!fdt_setprop_string(dt,n,"status","disabled")); deny();
    for (unsigned i=0;i<4;++i) {
        uint64_t bad[]={0x60000000,0xbe000000,0xbf001000,0xc0000000};
        fdt64_t reg[]={cpu_to_fdt64(bad[i]),cpu_to_fdt64(0x400000)};
        n=reset(name); assert(!fdt_setprop(dt,n,"reg",reg,sizeof reg)); deny();
    }
    reset(name); assert(!fdt_add_mem_rsv(dt,0xbf002000,4096)); deny();
    puts("PASS QNX loader handoff, resolved radio pools, device match and 10 invalid cases");
}
