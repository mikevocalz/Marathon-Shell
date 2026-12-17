#include "m4u-service.h"
#include <stdatomic.h>
#include <string.h>
static void sync_tables(void) {
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    atomic_thread_fence(memory_order_seq_cst);
#endif
}
static int poison(struct camera_domain *d) { d->poisoned=1; return -1; }
static int invalidate(struct camera_domain *d) {
    sync_tables();
    if (d->invalidate(d->ctx,d->iova,d->iova+(R1_L2_COUNT<<20)-1)) return poison(d);
    sync_tables();
    return 0;
}
static int publish(void *ctx,uint64_t pa,size_t n,uint64_t *out) {
    struct camera_domain *d=ctx;
    if (d->poisoned || d->live || !out || n!=R1_CAM_DMA || d->owner(d->ctx) ||
        camera_prepare_tables(d->scratch,d->scratch_pa,pa,d->iova,0)) return 1;
    unsigned start=d->iova>>20;
    for (unsigned i=start;i<start+R1_L2_COUNT;i++)
        if (d->root[i]) return 1;
    sync_tables();
    d->live=1;
    for (unsigned i=start;i<start+R1_L2_COUNT;i++)
        d->root[i]=d->scratch->directory[i];
    if (invalidate(d)) return -1;
    *out=d->iova;
    return 0;
}
static int drain(void *ctx,uint64_t va,size_t n) {
    struct camera_domain *d=ctx;
    if (!d->live || d->poisoned || va!=d->iova || n!=R1_CAM_DMA ||
        d->owner(d->ctx) || d->drain(d->ctx)) return poison(d);
    unsigned start=d->iova>>20;
    for (unsigned i=start;i<start+R1_L2_COUNT;i++)
        if (d->root[i]!=d->scratch->directory[i]) return poison(d);
    sync_tables();
    return 0;
}
static int retire(void *ctx,uint64_t va,size_t n) {
    struct camera_domain *d=ctx;
    if (drain(ctx,va,n)) return -1;
    unsigned start=d->iova>>20;
    for (unsigned i=start;i<start+R1_L2_COUNT;i++) d->root[i]=0;
    if (invalidate(d)) return -1;
    memset(d->scratch,0,sizeof *d->scratch);
    d->live=0;
    return 0;
}
int camera_domain_bind(struct camera_domain *d,struct r1_cam_m4u *s) {
    if (!d || !s || !d->root || !d->scratch || !d->owner || !d->drain ||
        !d->invalidate || d->live || d->poisoned ||
        ((uintptr_t)d->root&3) || ((uintptr_t)d->scratch&3)) return -1;
    uintptr_t root=(uintptr_t)d->root, tmp=(uintptr_t)d->scratch;
    if (root<=tmp ? tmp-root<16384 : root-tmp<sizeof *d->scratch) return -1;
    *s=(struct r1_cam_m4u){d,publish,drain,retire};
    return 0;
}
