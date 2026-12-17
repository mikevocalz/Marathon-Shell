#include "conn-io.h"
#include "board-radio.h"
#include <libfdt.h>
#include <time.h>
#ifdef __QNXNTO__
#include <sys/mman.h>
#endif

enum { RGU=0x10007000, INFRA=0x10001000, SPM=0x10006000, WIFI=0x18000000,
       RESET=RGU+0x18, CTRL=SPM+0x32c, EMI=INFRA+0x380, PERI=INFRA+0x388 };
static const uint32_t banks[]={RGU,INFRA,SPM};
static int granted(struct soc1_io *io) {
    return io && io->board && io->board->domain.ctx==io &&
        io->board->dma.context==io && io->exclusive && io->exclusive(io)==1;
}
int soc1_io_validate(const void *dt,size_t len,struct soc1_resources *p) {
    if(!dt || len<40 || soc1_resources(dt,len,p)) return -1;
    int bt=fdt_path_offset(dt,"/btif@1100c000"),size;
    const fdt32_t *clocks=fdt_getprop(dt,bt,"clocks",&size);
    if(!clocks || size!=16 || fdt32_ld(clocks+1)!=26 ||
       fdt32_ld(clocks)!=fdt32_ld(clocks+2) || fdt32_ld(clocks+3)!=38 ||
       fdt_stringlist_search(dt,bt,"clock-names","btifc")!=0 ||
       fdt_stringlist_search(dt,bt,"clock-names","apdmac")!=1) return -1;
    int provider=fdt_node_offset_by_phandle(dt,fdt32_ld(clocks));
    if(provider<0 || fdt_node_check_compatible(dt,provider,"mediatek,mt6765-infracfg")) return -1;
    const fdt32_t *cells=fdt_getprop(dt,provider,"#clock-cells",&size);
    if(!cells || size!=4 || fdt32_ld(cells)!=1) return -1;
    const fdt64_t *range=fdt_getprop(dt,provider,"reg",&size);
    if(!range || size!=16 || fdt64_ld(range)!=INFRA || fdt64_ld(range+1)!=4096) return -1;
    int bytes,n=fdt_path_offset(dt,"/consys@18002000");
    const fdt64_t *reg=fdt_getprop(dt,n,"reg",&bytes);
    if(!reg || bytes<144) return -1;
    for(unsigned i=0;i<3;i++)
        if(fdt64_ld(reg+2+i*2)!=banks[i] || fdt64_ld(reg+3+i*2)!=(i?4096:256)) return -1;
    return fdt64_ld(reg+8)!=WIFI+0x7000 || fdt64_ld(reg+9)!=4096 ||
        fdt64_ld(reg+10)!=WIFI+0xb1000 || fdt64_ld(reg+11)!=4096 ||
        fdt64_ld(reg+16)!=WIFI+0xc1000 || fdt64_ld(reg+17)!=4096 ? -1:0;
}
static void barrier(void) {
#if defined(__aarch64__)
    __asm__ volatile("dsb osh" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}
static volatile uint32_t *location(struct soc1_io *io,uint32_t a) {
    if(!granted(io) || !io->active || (a&3)) return NULL;
    for(unsigned i=0;i<3;i++)
        if(a-banks[i]<(i?4096u:256u) && io->bank[i])
            return io->bank[i]+(a-banks[i])/4;
    struct soc1_board *b=io->board;
    if(a-WIFI<0x100000 && b->power.state==SOC1_POWERED &&
       b->wifi && b->aperture==0x100000) return b->wifi+(a-WIFI)/4;
    return NULL;
}
static int get(void *ctx,uint32_t a,uint32_t *out) {
    switch(a) {
    case INFRA+0x90: case CTRL: case SPM+0x180: case SPM+0x184:
    case INFRA+0x220: case INFRA+0x250: case INFRA+0x228: case INFRA+0x258:
    case EMI: case PERI: case RESET:
    case WIFI+0x7000: case WIFI+0xb1010: case WIFI+0x2000: case WIFI+0x2004:
    case WIFI+0x2114: case WIFI+0xc1204: case WIFI+0x2150: case WIFI+0x2600: break;
    default:return -1;
    }
    volatile uint32_t *p=location(ctx,a);
    if(!p || !out) return -1;
    barrier();
    uint32_t v=*p;
    barrier();
    if(v==UINT32_MAX || !granted(ctx)) return -1;
    *out=v;
    return 0;
}
static int held(void *ctx) {
    uint32_t v;
    return get(ctx,RESET,&v)?-1:(int)((v>>12)&1);
}
static int allowed(struct soc1_io *io) {
    if(!granted(io) || !io->active) return 0;
    struct soc1_domain *d=&io->board->domain;
    return d->protected_pool && d->protected_pool(io,io->pools.shared,4194304)==1 &&
        d->protected_pool(io,io->pools.wifi,3145728)==1 && held(io)==1;
}
static int put(void *ctx,uint32_t a,uint32_t v) {
    struct soc1_io *io=ctx;
    if(!allowed(io)) return -1;
    enum soc1_power_state state=io->board->power.state;
    uint32_t mask=0,field=0,old;
    switch(a) {
    case INFRA+0x80: case INFRA+0x84:
        if(state!=SOC1_POWERED || io->clock!=BTIF_PENDING || v!=0x80000000u) return -1;
        break;
    case CTRL:
        if(state!=SOC1_TRANSITION || get(io,a,&old) || ((old^v)&~31u)) return -1;
        break;
    case INFRA+0x2a0: case INFRA+0x2a4:
        if(state!=SOC1_TRANSITION || (v!=0x2000 && v!=0x14000)) return -1;
        break;
    case INFRA+0x2a8: case INFRA+0x2ac:
        if(state!=SOC1_TRANSITION || v!=0x40000) return -1;
        break;
    case RESET:
        if(state!=SOC1_POWERED || !io->board->domain.ready ||
           get(io,a,&old) || !(old&0x1000) || v!=(0x88000000u|(old&0xffefff))) return -1;
        break;
    case WIFI+0x7000:
        if(state!=SOC1_POWERED || v!=0x30000) return -1;
        break;
    case EMI:mask=0xfff;field=io->pools.emi_field;break;
    case PERI:mask=0xfff0000;field=io->pools.peripheral_field;break;
    case WIFI+0x2114:mask=0xffff;field=0x17;break;
    case WIFI+0xc1204:mask=1;break;
    case WIFI+0x2150:mask=field=0x208001;break;
    default:return -1;
    }
    if(mask && (state!=SOC1_POWERED || get(io,a,&old) || v!=((old&~mask)|field))) return -1;
    volatile uint32_t *p=location(io,a);
    if(!p) return -1;
    barrier();
    *p=v;
    barrier();
    return granted(io)?0:-1;
}
static uint64_t now(void *ctx) {
    struct timespec ts;
    if(!granted(ctx) || clock_gettime(CLOCK_MONOTONIC,&ts)) return UINT64_MAX;
    return (uint64_t)ts.tv_sec*1000000+ts.tv_nsec/1000;
}
static int wait_us(void *ctx,unsigned us) {
    if(!granted(ctx) || !us || us>1000000) return -1;
    struct timespec ts={.tv_sec=us/1000000,.tv_nsec=(us%1000000)*1000};
    return nanosleep(&ts,NULL) || !granted(ctx)?-1:0;
}
int soc1_io_configure(struct soc1_io *io,struct soc1_board *b,int (*exclusive)(void *)) {
    if(!io || !b || !exclusive || io->board || io->active || b->attempted ||
       b->power.state!=SOC1_COLD || b->domain.ctx || b->dma.context ||
       b->domain.read32 || b->domain.write32 || b->domain.held_in_reset ||
       b->domain.delay_us || b->dma.now || b->io) return -1;
    io->board=b;io->exclusive=exclusive;
    b->io=io;
    b->domain.ctx=b->dma.context=io;
    b->domain.read32=get;b->domain.write32=put;b->domain.held_in_reset=held;
    b->domain.delay_us=wait_us;b->dma.now=now;
    return 0;
}
int soc1_io_close(struct soc1_io *io) {
    if(!io || !io->board || io->clock!=BTIF_IDLE || io->board->wifi ||
       io->board->power.state==SOC1_TRANSITION || io->board->power.state==SOC1_POWERED) return -1;
    io->active=0;
    for(unsigned i=0;i<3;i++) {
        if(!io->bank[i]) continue;
#ifdef __QNXNTO__
        if(munmap_device_memory((void *)io->bank[i],4096)) return -1;
#else
        return -1;
#endif
        io->bank[i]=NULL;
    }
    return 0;
}
int soc1_io_open(struct soc1_io *io,const void *dt,size_t len) {
    if(!granted(io) || io->active || io->board->power.state!=SOC1_COLD ||
       io->bank[0] || io->bank[1] || io->bank[2] || soc1_io_validate(dt,len,&io->pools)) return -1;
#ifdef __QNXNTO__
    for(unsigned i=0;i<3;i++) {
        void *p=mmap_device_memory(NULL,4096,PROT_READ|PROT_WRITE|PROT_NOCACHE,0,banks[i]);
        if(p==MAP_FAILED) goto fail;
        io->bank[i]=p;
    }
    if(!granted(io)) goto fail;
    io->active=1;
    return 0;
fail:
    soc1_io_close(io);
#endif
    return -1;
}
/* CLK_IFR_BTIF is IFR2 bit 31. SET gates the clock and CLR enables it.
 * The PIO path never votes for AP DMA. Keep an inherited vote intact. */
int soc1_btif_clock(struct soc1_io *io,int enable,uint64_t end) {
    uint32_t status;
    const uint32_t bit=0x80000000u;
    if(!allowed(io) || io->board->power.state!=SOC1_POWERED ||
       (enable!=0 && enable!=1) || io->clock==BTIF_PENDING ||
       (enable && io->clock!=BTIF_IDLE) || (!enable && io->clock==BTIF_IDLE) ||
       now(io)>=end || get(io,INFRA+0x90,&status)) return -1;
    if(enable && !(status&bit)) {
        io->clock=BTIF_INHERITED;
        return 0;
    }
    if(!enable && (status&bit)) return -1;
    if(!enable && io->clock==BTIF_INHERITED) {
        io->clock=BTIF_IDLE;
        return 0;
    }
    io->clock=BTIF_PENDING;
    if(now(io)>=end || put(io,enable?INFRA+0x84:INFRA+0x80,bit)) return -1;
    for(unsigned i=0;i<1000;i++) {
        if(now(io)>=end || !allowed(io) || get(io,INFRA+0x90,&status)) return -1;
        if((status&bit)==(enable?0:bit) && now(io)<end) {
            io->clock=enable?BTIF_ENABLED:BTIF_IDLE;
            return 0;
        }
        if(io->board->domain.delay_us(io,10)) break;
    }
    return -1;
}
