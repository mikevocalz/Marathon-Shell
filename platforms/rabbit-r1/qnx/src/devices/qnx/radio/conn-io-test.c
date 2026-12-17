#include "conn-io.h"
#include "board-radio.h"
#include <assert.h>
#include <stdio.h>
#include <libfdt.h>
static _Alignas(16) unsigned char dt[262144];
static uint32_t rgu[1024],infra[1024],spm[1024],wifi[262144];
static struct soc1_board b;
static struct soc1_io io;
static int owner=1,protected=1;
static int exclusive(void *ctx) {assert(ctx==&io);return owner;}
static int pool(void *ctx,uint64_t addr,size_t n) {
    assert(ctx==&io);
    return protected && ((addr==io.pools.shared && n==4194304) ||
        (addr==io.pools.wifi && n==3145728));
}
static int stuck;
static int ack(void *ctx,unsigned us) {
    assert(ctx==&io && us==10);
    if(stuck) return -1;
    if(infra[0x80/4]) infra[0x90/4]|=0x80000000u;
    else if(infra[0x84/4]) infra[0x90/4]&=0x7fffffffu;
    return 0;
}
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t len=fread(dt,1,sizeof dt,f);fclose(f);
    assert(!soc1_io_configure(&io,&b,exclusive));
    assert(soc1_io_configure(&io,&b,exclusive));
    struct soc1_domain *d=&b.domain;
    d->protected_pool=pool;
    assert(d->held_in_reset(&io)==-1);
    int n=fdt_path_offset(dt,"/consys@18002000"),bytes;
    fdt64_t *reg=fdt_getprop_w(dt,n,"reg",&bytes);
    assert(reg && bytes>=144);
    /* Invalid RGU size must fail before any OS mapping is attempted. */
    fdt64_st(reg+3,128);
    assert(soc1_io_open(&io,dt,len) && !io.active && !io.bank[0]);
    fdt64_st(reg+3,256);
    int bt=fdt_path_offset(dt,"/btif@1100c000");
    fdt32_t *clk=fdt_getprop_w(dt,bt,"clocks",&bytes);
    assert(clk && bytes==16);
    fdt32_st(clk+1,38);
    assert(soc1_io_validate(dt,len,&io.pools));
    fdt32_st(clk+1,26);
    assert(!soc1_io_validate(dt,len,&io.pools));
    io.bank[0]=rgu;io.bank[1]=infra;io.bank[2]=spm;io.active=1;
    rgu[6]=UINT32_MAX;
    assert(d->held_in_reset(&io)==-1);
    rgu[6]=0x1005;
    uint32_t v;
    assert(d->held_in_reset(&io)==1 && d->read32(&io,0x18002000,&v));
    assert(d->read32(&io,0x10007019,&v) && d->read32(&io,0x1000701c,&v));
    assert(d->read32(&io,0x100012a0,&v) && d->write32(&io,0x10006180,2));
    assert(d->write32(&io,0x1000632c,0x16));
    b.power.state=SOC1_TRANSITION;
    assert(soc1_io_close(&io));
    spm[0x32c/4]=0x10012;
    assert(d->write32(&io,0x1000632c,0x16));
    assert(!d->write32(&io,0x1000632c,0x10016) && spm[0x32c/4]==0x10016);
    assert(d->write32(&io,0x100012a0,0x2001));
    assert(!d->write32(&io,0x100012a0,0x2000) && infra[0x2a0/4]==0x2000);
    owner=0;
    assert(d->write32(&io,0x100012a0,0x14000) && infra[0x2a0/4]==0x2000);
    assert(b.dma.now(&io)==UINT64_MAX && d->delay_us(&io,10));
    owner=1;protected=0;
    assert(d->write32(&io,0x100012ac,0x40000) && !infra[0x2ac/4]);
    protected=1;
    b.power.state=SOC1_POWERED;b.wifi=wifi;b.aperture=sizeof wifi;
    int (*saved)(void *,unsigned)=d->delay_us;
    d->delay_us=ack;
    uint64_t end=b.dma.now(&io)+500000;
    assert(!soc1_btif_clock(&io,1,end) && io.clock==BTIF_INHERITED);
    assert(!soc1_btif_clock(&io,0,end) && !infra[0x80/4] && !infra[0x84/4]);
    infra[0x90/4]=0x80000042;
    assert(soc1_btif_clock(&io,1,0) && !infra[0x84/4]);
    assert(!soc1_btif_clock(&io,1,end) && io.clock==BTIF_ENABLED && infra[0x90/4]==0x42);
    assert(!soc1_btif_clock(&io,0,end) && io.clock==BTIF_IDLE && infra[0x90/4]==0x80000042);
    assert(infra[0x80/4]==0x80000000 && infra[0x84/4]==0x80000000);
    stuck=1;
    assert(soc1_btif_clock(&io,1,end) && io.clock==BTIF_PENDING);
    assert(soc1_btif_clock(&io,1,end) && soc1_io_close(&io));
    io.clock=BTIF_IDLE; /* reset test fixture */
    d->delay_us=saved;
    wifi[0xb1010/4]=0x10020300;
    wifi[0x2000/4]=wifi[0x2004/4]=0x8a00;
    assert(d->write32(&io,0x10001380,0x1234));
    assert(!soc1_domain_prepare(d,dt,len));
    assert(infra[0x380/4]==io.pools.emi_field && infra[0x388/4]==io.pools.peripheral_field);
    assert(d->write32(&io,0x10007018,5) && d->write32(&io,0x10007018,0x88000004));
    assert(rgu[6]==0x1005);
    wifi[0x2600/4]=0x1d1e;
    assert(!soc1_domain_start_mcu(d,b.dma.now,b.dma.now(&io)+500000));
    assert(rgu[6]==0x88000005 && wifi[0x2114/4]==0x17 && wifi[0x2150/4]==0x208001);
    assert(d->write32(&io,0x18007000,0x30000));
    puts("PASS CONN mapped register model, BTIF clock, ownership, remap and MCU release");
}
