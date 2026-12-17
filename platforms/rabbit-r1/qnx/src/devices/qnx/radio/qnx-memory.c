#include "qnx-memory.h"
#include "board-radio.h"
#include <sys/syspage.h>
#include <sys/mman.h>
#include <aarch64/mmu.h>
#include <libfdt.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

enum { SHARED=4194304, DMA=3145728, WIFI=1048576, BTIF=4096 };
static int overlap(uint64_t lo,uint64_t hi,const struct soc1_resources *r) {
    return (lo<r->shared+SHARED && hi>=r->shared) ||
           (lo<r->wifi+DMA && hi>=r->wifi);
}
static const char *label(const struct asinfo_entry *a) {
    const char *strings=(const char *)SYSPAGE_ENTRY(strings);
    size_t n=SYSPAGE_ENTRY_SIZE(strings);
    if(a->name>=n || !memchr(strings+a->name,0,n-a->name)) return NULL;
    return strings+a->name;
}
int soc1_memory_open(struct soc1_memory *m) {
    if(!m || m->wifi || m->btif || m->tree || m->bound || m->shared || m->dma) return EBUSY;
    unsigned stride=SYSPAGE_ELEMENT_SIZE(asinfo),len=SYSPAGE_ENTRY_SIZE(asinfo);
    if(stride<sizeof(struct asinfo_entry) || len%stride) return EPROTO;
    const struct asinfo_entry *tree=NULL;
    unsigned count=len/stride,ram=0;
    for(unsigned i=0;i<count;i++) {
        const struct asinfo_entry *a=SYSPAGE_ARRAY_IDX(asinfo,i);
        const char *name=label(a);
        if(!name) return EILSEQ;
        /* Startup records a zero-byte sysram span before the IFS. */
        if(!strcmp(name,"sysram") && a->end<a->start && a->end+1==a->start) continue;
        if(a->end<a->start && (!strcmp(name,"sysram") || !strcmp(name,"fdt"))) return ERANGE;
        if(!strcmp(name,"sysram")) ram++;
        if(strcmp(name,"fdt")) continue;
        if(tree) return EEXIST;
        tree=a;
    }
    if(!tree || !ram) return ENOENT;
    if(tree->end-tree->start>=2097152 || tree->start%8) return EOVERFLOW;
    size_t size=tree->end-tree->start+1;
    void *dt=mmap_device_memory(NULL,size,PROT_READ,0,tree->start);
    if(dt==MAP_FAILED) return errno;
    struct soc1_resources r;
    int err=ENODEV;
    if(soc1_resources(dt,size,&r)) goto fail;
    err=EADDRINUSE;
    for(unsigned i=0;i<count;i++) {
        const struct asinfo_entry *a=SYSPAGE_ARRAY_IDX(asinfo,i);
        if(a->end>=a->start && (a==tree || !strcmp(label(a),"sysram")) && overlap(a->start,a->end,&r)) goto fail;
    }
    *m=(struct soc1_memory){.tree=dt,.bytes=size,.radio=r};
    return 0;
fail:
    munmap_device_memory(dt,size);
    return err;
}
/* These are no-map DRAM carveouts outside sysram. Specify normal uncached
 * memory explicitly so descriptor and firmware copies can be unaligned. */
static void *map_pool(uint64_t phys,size_t bytes) {
    int fd=shm_open(SHM_ANON,O_RDWR|O_CREAT,0600);
    if(fd<0) return NULL;
    void *p=MAP_FAILED;
    if(!shm_ctl_special(fd,SHMCTL_PHYS,phys,bytes,ARM_SHMCTL_NC))
        p=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if(p==MAP_FAILED) return NULL;
    off64_t base;
    size_t span;
    if(!p || ((uintptr_t)p&4095) || mem_offset64(p,NOFD,bytes,&base,&span) ||
       base<0 || (uint64_t)base!=phys || span<bytes) {
        munmap(p,bytes);
        return NULL;
    }
    return p;
}
static int held(struct soc1_board *b,const struct soc1_resources *r) {
    struct soc1_domain *d=&b->domain;
    return d->held_in_reset && d->protected_pool &&
           d->held_in_reset(d->ctx)==1 &&
           d->protected_pool(d->ctx,r->shared,SHARED)==1 &&
           d->protected_pool(d->ctx,r->wifi,DMA)==1;
}
int soc1_memory_bind(struct soc1_memory *m,struct soc1_board *b) {
    struct soc1_resources r;
    if(!m || !b || !m->tree || m->wifi || m->btif || b->wifi || b->dma.pdma || b->btif.base || m->shared || m->dma || m->bound ||
       b->attempted || b->shared || b->dma.pool || b->dma.prepared ||
       b->domain.retired || b->domain.ready || soc1_resources(m->tree,m->bytes,&r) ||
       r.shared!=m->radio.shared || r.wifi!=m->radio.wifi) return EINVAL;
    if(!held(b,&r)) return EACCES;
    void *shared=map_pool(r.shared,SHARED);
    if(!shared) return EIO;
    void *dma=map_pool(r.wifi,DMA);
    /* soc1_resources checks the exact Wi-Fi aperture and BTIF bank in
     * the live tree. Mapping does not read or write their registers. */
    int prot=PROT_READ|PROT_WRITE|PROT_NOCACHE;
    void *wifi=dma?mmap_device_memory(NULL,WIFI,prot,0,0x18000000):MAP_FAILED;
    void *btif=wifi!=MAP_FAILED?mmap_device_memory(NULL,BTIF,prot,0,r.btif):MAP_FAILED;
    if(btif==MAP_FAILED || !held(b,&r)) {
        if(btif!=MAP_FAILED) munmap_device_memory(btif,BTIF);
        if(wifi!=MAP_FAILED) munmap_device_memory(wifi,WIFI);
        if(dma) munmap(dma,DMA);
        munmap(shared,SHARED);
        return btif==MAP_FAILED?EIO:EACCES;
    }
    m->shared=b->shared=shared;b->shared_size=SHARED;b->shared_phys=r.shared;
    m->dma=b->dma.pool=dma;b->dma.bytes=DMA;b->dma.physical=(uint32_t)r.wifi;
    m->wifi=wifi;m->btif=btif;
    b->wifi=wifi;b->aperture=WIFI;
    b->dma.pdma=b->wifi+0x4000/4;b->dma.register_bytes=4096;
    m->bound=b;
    return 0;
}
int soc1_memory_close(struct soc1_memory *m) {
    if(!m || !m->tree) return EINVAL;
    struct soc1_board *b=m->bound;
    if(b) {
        if(b->power.state==SOC1_TRANSITION || b->power.state==SOC1_POWERED)
            return EBUSY;
        if(b->wifi!=m->wifi || (b->btif.base && b->btif.base!=m->btif) ||
           b->shared!=m->shared || b->dma.pool!=m->dma || !held(b,&m->radio))
            return EBUSY;
        b->shared=NULL;b->shared_size=b->shared_phys=0;
        b->dma.pool=NULL;b->dma.bytes=b->dma.physical=0;
        b->wifi=NULL;b->aperture=0;
        b->dma.pdma=NULL;b->dma.register_bytes=0;b->dma.lpctl=NULL;
        b->cold_btif=NULL;b->btif=(struct btif_port){0};
        m->bound=NULL;
    }
    if(m->btif && munmap_device_memory(m->btif,BTIF)) return errno;
    m->btif=NULL;
    if(m->wifi && munmap_device_memory(m->wifi,WIFI)) return errno;
    m->wifi=NULL;
    if(m->dma && munmap(m->dma,DMA)) return errno;
    m->dma=NULL;
    if(m->shared && munmap(m->shared,SHARED)) return errno;
    m->shared=NULL;
    if(munmap_device_memory(m->tree,m->bytes)) return errno;
    *m=(struct soc1_memory){0};
    return 0;
}
