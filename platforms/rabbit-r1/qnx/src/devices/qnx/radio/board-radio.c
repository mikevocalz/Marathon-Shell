#include "board-radio.h"
#include "conn-io.h"
#include "../../../../physical/storage/msdc.h"
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <openssl/sha.h>

enum { SHARED_BYTES=0x400000, DMA_BYTES=0x300000, WINDOW=0x100000 };
/* The pinned Rabbit WMT_SOC.cfg selects co_clock_flag=1. Do not assume
 * that profile for a replacement board or a different firmware bundle. */
static int stock_clock(const struct firmware_blob *cfg) {
    static const uint8_t expected[32]={
        0x68,0x45,0xe0,0xf3,0x02,0x19,0xd5,0xae,0xda,0xf3,0x79,0x1b,0x83,0x18,0xea,0xaf,
        0x7a,0xe2,0x2d,0x00,0x87,0x70,0x22,0x68,0xa8,0x15,0xc8,0x72,0x42,0x43,0xe2,0xe8};
    uint8_t out[32];
    return cfg->bytes && cfg->size==121 && SHA256(cfg->bytes,cfg->size,out) &&
           !memcmp(out,expected,sizeof out);
}
static int live(struct soc1_board *b,int reset,uint64_t end) {
    struct soc1_domain *d=&b->domain;
    struct soc1_axi *a=&b->dma;
    return a->now(a->context)<end && d->ready && !d->retired &&
           d->protected_pool(d->ctx,d->resources.shared,SHARED_BYTES)==1 &&
           d->protected_pool(d->ctx,d->resources.wifi,DMA_BYTES)==1 &&
           (reset ? d->held_in_reset(d->ctx) : a->owned(a->context))==1;
}
static int disjoint(const void *p,size_t size,const void *q,size_t len) {
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q;
    return a<=b ? b-a>=size : a-b>=len;
}
static void sync_emi(void) {
#ifdef __aarch64__
    __asm__ volatile("dsb osh" ::: "memory");
#else
    atomic_thread_fence(memory_order_seq_cst);
#endif
}
/* The gaps contain unrelated controller state. Never zero them or copy
 * the entire private staging allocation over shared memory. */
static int publish(struct soc1_board *b,const uint8_t *stage,size_t at,size_t n,
                   int reset,uint64_t end) {
    if(!n || at>=SHARED_BYTES || n>SHARED_BYTES-at) return -1;
    while(n) {
        size_t chunk=n<4096?n:4096;
        if(!live(b,reset,end)) return -1;
        memcpy(b->shared+at,stage+at,chunk);
        sync_emi();
        if(!live(b,reset,end) || memcmp(b->shared+at,stage+at,chunk)) return -1;
        at+=chunk;
        n-=chunk;
    }
    return 0;
}
static void discard(void *p,size_t n) {
    volatile unsigned char *q=p;
    while(n--) *q++=0;
}
int soc1_board_start(struct soc1_board *b,const void *tree,size_t bytes,
                     const struct r1_bus *storage,const struct firmware_blob files[5],
                     const struct soc1_policy *policy,uint64_t end) {
    struct soc1_resources r;
    if(!b || b->attempted || b->session.attempted || !files || !storage ||
       !soc1_policy_valid(policy) || !stock_clock(&b->wmt_config) || !tree || bytes<40 || soc1_resources(tree,bytes,&r))
        return -1;
    struct soc1_domain *d=&b->domain;
    struct soc1_axi *a=&b->dma;
    struct btif_port *t=&b->btif;
    if(b->cold_btif) {
#if defined(__QNXNTO__) && defined(__aarch64__)
        if(t->base || b->power.domain!=d || b->power.state!=SOC1_COLD ||
           b->power.now!=a->now || !b->power.rails) return -1;
#else
        return -1;
#endif
    } else if(!t->base || !t->status || !t->put || !t->get || !t->now) return -1;
    if(d->retired || d->ready || a->lpctl || !soc1_axi_valid(a) ||
       !d->held_in_reset || !d->protected_pool || !d->delay_us ||
       !d->read32 || !d->write32 || !a->owned || !a->now || d->ctx!=a->context ||
       !b->admit_wlan || !b->authorize_dma ||
       !b->wifi || b->aperture!=WINDOW || ((uintptr_t)b->wifi&3) ||
       a->pdma!=b->wifi+0x4000/4 || a->register_bytes<0x588 ||
       !a->pool || a->bytes!=DMA_BYTES || a->physical!=r.wifi ||
       !b->shared || b->shared_phys!=r.shared || b->shared_size!=SHARED_BYTES ||
       ((uintptr_t)a->pool&15) || ((uintptr_t)b->shared&15) ||
       !disjoint(a->pool,DMA_BYTES,b->shared,SHARED_BYTES) ||
       !disjoint(a->pool,DMA_BYTES,(const void *)b->wifi,WINDOW) ||
       !disjoint(b->shared,SHARED_BYTES,(const void *)b->wifi,WINDOW) ||
       a->now(a->context)>=end || d->held_in_reset(d->ctx)!=1) return -1;
    for(unsigned i=0;i<5;i++) {
        if(!files[i].bytes || !disjoint(files[i].bytes,files[i].size,b->shared,SHARED_BYTES) ||
           !disjoint(files[i].bytes,files[i].size,a->pool,DMA_BYTES)) return -1;
    }
    struct r1_calibration cal;
    struct soc1_image image;
    uint8_t *stage=malloc(SHARED_BYTES);
    if(!stage) return -1;
    int rc=-1;
    if(r1_msdc_factory_radio(storage,&cal,b->bluetooth_address) ||
       soc1_stage_verified(&image,files,cal.bytes,sizeof cal.bytes,stage,SHARED_BYTES) ||
       a->now(a->context)>=end) goto done;

    b->attempted=1;
#if defined(__QNXNTO__) && defined(__aarch64__)
    if(b->cold_btif && (soc1_power_on(&b->power,tree,bytes,end) ||
       (b->io && soc1_btif_clock(b->io,1,end)) ||
       btif_prepare(b->cold_btif) || btif_bind_mapped(t,b->cold_btif,4096,end))) goto done;
#endif
    if(soc1_domain_prepare(d,tree,bytes) || r.shared!=d->resources.shared ||
       r.wifi!=d->resources.wifi) goto done;
    /* Rabbit wmt_ic_soc.c: ROM downloads use the low 24 bits of the
     * WMT address and exclude the 48-byte wmt_rom_patch header. */
    for(unsigned i=0;i<3;i++) {
        const uint8_t *p=image.patches[i].address;
        size_t at=p[0]|(p[1]<<8)|(p[2]<<16);
        if(publish(b,stage,at,files[i].size-48,1,end)) goto done;
    }
    if(!live(b,1,end) || soc1_domain_start_mcu(d,a->now,end) ||
       a->now(a->context)>=end || btif_patch_pio(t,&image.classic,end) ||
       btif_reset_pio(t,end) || soc1_conn_start(&b->conn,t,d->delay_us,d->ctx,end) ||
       a->now(a->context)>=end || b->admit_wlan(d->ctx,end) ||
       publish(b,stage,0x177000,0x75470,0,end) ||
       publish(b,stage,0x1fe000,0x236d0,0,end) || !live(b,0,end)) goto done;
    rc=soc1_start_discovery(&b->session,a,b->wifi,b->aperture,&image,policy,
                            b->authorize_dma,d->delay_us,end);
done:
    if(rc && b->attempted) {
        d->retired=1;
        d->ready=0;
        b->conn.ready=0;
        a->poisoned=1;
    }
    discard(&cal,sizeof cal);
    discard(&image,sizeof image);
    free(stage);
    return rc;
}
