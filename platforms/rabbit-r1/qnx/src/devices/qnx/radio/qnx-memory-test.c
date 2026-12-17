/* QEMU only. Exercise mappings without reading or writing either pool. */
#include "qnx-memory.h"
#include "board-radio.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
static int reset=1,checks,deny;
static int held(void *ctx) {return ctx==&reset?reset:0;}
static int granted(void *ctx,uint64_t base,size_t n) {
    assert(ctx==&reset);
    assert((base==0xbf000000 && n==4194304) || (base==0xbe000000 && n==3145728));
    return ++checks!=deny;
}
int main(void) {
    struct soc1_memory m={0};
    struct soc1_board b={.domain={.ctx=&reset,.held_in_reset=held,.protected_pool=granted}};
    int rc=soc1_memory_open(&m);
    fprintf(stderr,"QNX startup memory open %d\n",rc);
    assert(!rc && soc1_memory_open(&m)==EBUSY);
    assert(m.radio.shared==0xbf000000 && m.radio.wifi==0xbe000000);
    for(deny=1;deny<=4;deny++) {
        checks=0;
        rc=soc1_memory_bind(&m,&b);
        fprintf(stderr,"QNX grant check %d rc %d\n",deny,rc);
        assert(rc==EACCES && !b.shared && !b.dma.pool && !m.bound);
    }
    deny=checks=0;
    assert(!soc1_memory_bind(&m,&b) && checks==4);
    assert(b.shared && b.dma.pool && b.shared_size==4194304 && b.dma.bytes==3145728);
    assert(m.btif && b.wifi && b.aperture==1048576 && b.dma.pdma==b.wifi+4096);
    assert(soc1_memory_bind(&m,&b)==EINVAL);
    b.power.state=SOC1_TRANSITION;
    assert(soc1_memory_close(&m)==EBUSY && b.shared && b.dma.pool);
    b.power.state=SOC1_POWERED;
    assert(soc1_memory_close(&m)==EBUSY && b.shared && b.dma.pool);
    b.power.state=SOC1_STOPPED;
    reset=0;
    assert(soc1_memory_close(&m)==EBUSY && b.shared && b.dma.pool);
    reset=1;
    assert(!soc1_memory_close(&m) && !b.shared && !b.dma.pool && !m.tree && !b.wifi && !m.btif && !b.dma.pdma);
    assert(!soc1_memory_open(&m) && !soc1_memory_close(&m));
    puts("PASS QNX live FDT, uncached physical mappings, revoked grants, reset and reopen");
}
