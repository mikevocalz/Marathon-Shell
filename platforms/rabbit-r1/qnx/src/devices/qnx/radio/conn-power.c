#include "conn-power.h"
#include <libfdt.h>
#include <string.h>
/* Rabbit MT6765 clk-mt6765-pg.c, spm_mtcmos_ctrl_conn_{pwr,bus_prot}.
 * The domain reset below is distinct from the MCU reset in domain.c. */
enum { CTRL=0x1000632c,STATUS=0x10006180,SECOND=0x10006184,
       ENABLE=0x10001220,ENABLE1=0x10001250,ACK=0x10001228,ACK1=0x10001258,
       SET=0x100012a0,CLR=0x100012a4,SET1=0x100012a8,CLR1=0x100012ac,
       FIRST=1u<<13,AUX=1u<<18,LAST=(1u<<14)|(1u<<16),STA=2,
       RESET_B=1,ISO=2,ON=4,ON2=8,GATED=16,OFF=ISO|GATED,UP=RESET_B|ON|ON2 };
static int clock_tree(const void *dt,size_t len,struct soc1_resources *r) {
    if(soc1_resources(dt,len,r)) return -1;
    int n=fdt_path_offset(dt,"/consys@18002000"),bytes;
    const fdt32_t *clk=fdt_getprop(dt,n,"clocks",&bytes);
    if(!clk || bytes!=8 || fdt32_ld(clk+1)!=1 ||
       fdt_stringlist_search(dt,n,"clock-names","conn")!=0) return -1;
    int scp=fdt_node_offset_by_phandle(dt,fdt32_ld(clk));
    if(scp<0 || fdt_node_check_compatible(dt,scp,"mediatek,mt6765-scpsys")) return -1;
    const char *status=fdt_getprop(dt,scp,"status",&bytes);
    if(status && (bytes!=5 || memcmp(status,"okay",5))) return -1;
    const fdt32_t *cells=fdt_getprop(dt,scp,"#clock-cells",&bytes);
    if(!cells || bytes!=4 || fdt32_ld(cells)!=1) return -1;
    const fdt64_t *reg=fdt_getprop(dt,scp,"reg",&bytes);
    if(!reg || bytes<32 || fdt64_ld(reg)!=0x10001000 || fdt64_ld(reg+1)!=4096 ||
       fdt64_ld(reg+2)!=0x10006000 || fdt64_ld(reg+3)!=4096) return -1;
    const fdt64_t *conn=fdt_getprop(dt,n,"reg",&bytes);
    return !conn || bytes<64 || memcmp(conn+4,reg,32)?-1:0;
}
static int live(struct soc1_power *p,uint64_t end) {
    struct soc1_domain *d=p->domain;
    return d && p->now && p->rails && d->read32 && d->write32 && d->delay_us &&
        d->held_in_reset && d->protected_pool && p->now(d->ctx)<end &&
        d->held_in_reset(d->ctx)==1 &&
        d->protected_pool(d->ctx,p->pools.shared,4194304)==1 &&
        d->protected_pool(d->ctx,p->pools.wifi,3145728)==1 && p->now(d->ctx)<end;
}
static int read_reg(struct soc1_power *p,unsigned reg,uint32_t *v,uint64_t end) {
    return !live(p,end) || p->domain->read32(p->domain->ctx,reg,v) || *v==UINT32_MAX;
}
static int put(struct soc1_power *p,unsigned reg,uint32_t v,uint64_t end) {
    return !live(p,end) || p->domain->write32(p->domain->ctx,reg,v);
}
static int expect(struct soc1_power *p,unsigned reg,unsigned mask,unsigned want,uint64_t end) {
    for(unsigned i=0;i<1000;i++) {
        uint32_t v;
        if(read_reg(p,reg,&v,end)) return -1;
        if((v&mask)==want) return 0;
        if(p->domain->delay_us(p->domain->ctx,10)) break;
    }
    return -1;
}
static int change(struct soc1_power *p,unsigned from,unsigned to,uint64_t end) {
    uint32_t v,after;
    if(read_reg(p,CTRL,&v,end) || (v&31)!=from ||
       put(p,CTRL,(v&~31u)|to,end) || read_reg(p,CTRL,&after,end)) return -1;
    return (after&31)==to?0:-1;
}
static int stable(struct soc1_power *p,int on,uint64_t end) {
    unsigned sta=on?STA:0;
    return expect(p,STATUS,STA,sta,end) || expect(p,SECOND,STA,sta,end);
}
int soc1_power_on(struct soc1_power *p,const void *dt,size_t bytes,uint64_t end) {
    if(!p || p->state!=SOC1_COLD || !dt || bytes<40 || clock_tree(dt,bytes,&p->pools) ||
       !live(p,end) || p->domain->retired || p->domain->ready ||
       expect(p,CTRL,31,OFF,end) || stable(p,0,end) ||
       expect(p,ENABLE,FIRST|LAST,FIRST|LAST,end) || expect(p,ENABLE1,AUX,AUX,end)) return -1;
    p->state=SOC1_TRANSITION;
    if(!live(p,end) || p->rails(1) || change(p,OFF,OFF|ON,end) ||
       change(p,OFF|ON,OFF|ON|ON2,end) || stable(p,1,end) ||
       change(p,OFF|ON|ON2,ISO|ON|ON2,end) || change(p,ISO|ON|ON2,ON|ON2,end) ||
       change(p,ON|ON2,UP,end) || put(p,CLR,LAST,end) || put(p,CLR,FIRST,end) ||
       put(p,CLR1,AUX,end) || expect(p,ENABLE,FIRST|LAST,0,end) ||
       expect(p,ENABLE1,AUX,0,end) || !live(p,end)) return -1;
    p->state=SOC1_POWERED;
    return 0;
}
int soc1_power_off(struct soc1_power *p,uint64_t end) {
    if(!p || p->state!=SOC1_POWERED || !live(p,end) || stable(p,1,end) ||
       expect(p,CTRL,31,UP,end)) return -1;
    p->state=SOC1_TRANSITION;
    /* The second bank has inverted acknowledgement polarity. */
    if(put(p,SET,FIRST,end) || expect(p,ACK,FIRST,FIRST,end) ||
       put(p,SET1,AUX,end) || expect(p,ACK1,AUX,0,end) ||
       put(p,SET,LAST,end) || expect(p,ACK,LAST,LAST,end) ||
       change(p,UP,UP|ISO,end) || change(p,UP|ISO,UP|OFF,end) ||
       change(p,UP|OFF,OFF|ON|ON2,end) || change(p,OFF|ON|ON2,OFF|ON2,end) ||
       change(p,OFF|ON2,OFF,end) || stable(p,0,end) || !live(p,end) || p->rails(0))
        return -1;
    p->state=SOC1_STOPPED;
    return 0;
}
