#include "axi.h"
#include <string.h>
#include <stdatomic.h>
/* gen4m chips/connac/connac.c and os/linux/hif/common/kal_pdma.c.
 * Firmware commands and data share HW TX3. Initial events use RX1.
 * Only the first part of the dedicated 3 MiB pool is used at startup. */
enum { RAW=0x400/4, RAWDESC=0x140000, RAWDATA=0x141000, BUFSIZE=4096 };
enum { COUNT=256, EVENTS=16, STRIDE=2304, RXD=4096, TXDATA=8192,
       RXDATA=TXDATA+COUNT*STRIDE, TX=0x330/4, RX=0x410/4,
       CMD=0x3f0/4, CMDD=0xa0000, CMDDATA=CMDD+4096 };
_Static_assert(RXDATA+EVENTS*STRIDE <= CMDD && CMDDATA+COUNT*STRIDE <= RAWDESC && RAWDATA+COUNT*BUFSIZE<=0x300000,
               "Radio DMA buffers must fit in the reserved region");
#define DONE UINT32_C(0x80000000)
#define LAST UINT32_C(0x40000000)
static void barrier(void) {
#ifdef __aarch64__
    __asm__ volatile("dsb osh" ::: "memory");
#else
    atomic_thread_fence(memory_order_seq_cst);
#endif
}
static int stop(struct soc1_axi *a) { a->poisoned=1; return -1; }
static uint64_t clock_us(void *p) {
    struct soc1_axi *a=p;
    return a->now(a->context);
}
static int rings_match(struct soc1_axi *a) {
    volatile uint32_t *r=a->pdma;
    return !r[0x53c/4] &&
        !r[0x50c/4] && !r[0x510/4] && !r[0x514/4] && !r[0x584/4] && !r[0x580/4] &&
        r[RAW]==a->physical+RAWDESC && r[RAW+1]==COUNT && r[RAW+2]==a->raw &&
        r[TX]==a->physical && r[RX]==a->physical+RXD &&
        r[TX+1]==COUNT && r[RX+1]==EVENTS &&
        r[TX+2]==a->tx && r[RX+2]==a->rx &&
        r[CMD]==a->physical+CMDD && r[CMD+1]==COUNT && r[CMD+2]==a->cmd;
}
static int live(struct soc1_axi *a) {
    volatile uint32_t *r=a->pdma;
    return a->prepared && a->bound && !a->poisoned && soc1_axi_owned(a) &&
           (r[0x208/4]&5)==5 && !(r[0x208/4]&0xba000180u) &&
           (!a->lpctl || !(r[0x1f0/4]&0x1f000006u)) && rings_match(a);
}
/* Connac field_conn in mt66xx_reg.h. The polling worker owns all
 * rings, leaves CPU interrupts masked, and checks MCU errors directly.
 * Never reset or resume traffic from a previous owner. */
enum { GLB=0x208/4, INT_MASK=0x204/4, PAUSE=0x224/4, APSRC=0x160/4,
       RX01=0x260/4, RX23=0x264/4, MCU_STATUS=0x1f0/4, MCU_MASK=0x1f4/4 };
static int stopped(struct soc1_axi *a,uint64_t end) {
    volatile uint32_t *r=a->pdma;
    return a->now(a->context)<end && soc1_axi_owned(a) &&
           !(r[GLB]&0xba00018fu) && !r[INT_MASK] && !r[PAUSE] &&
           !(r[MCU_STATUS]&0x1f000006u);
}
int soc1_axi_start_polling(struct soc1_axi *a,uint64_t end) {
    if(!a || !a->bound || !a->prepared || a->poisoned || !a->lpctl ||
       !a->now || !a->pdma || a->register_bytes<0x588 ||
       a->lpctl!=a->pdma+0x3000/4 || !stopped(a,end)) return -1;
    volatile uint32_t *r=a->pdma;
    /* Every unused hardware queue must be empty before enabling the
     * global DMA engines. In particular, TX0 must not contain data. */
    for(unsigned ring=0;ring<20;ring++) {
        if(ring==3 || ring==15 || ring==16 || ring==17) continue;
        if(!stopped(a,end)) return stop(a);
        for(unsigned word=0;word<4;word++)
            if(r[0x300/4+4*ring+word]) return stop(a);
    }
    uint32_t ack=r[APSRC];
    if(ack==UINT32_MAX || !stopped(a,end)) return stop(a);
    r[APSRC]=ack|16u;
    if(!stopped(a,end) || r[APSRC]!=(ack|16u)) return stop(a);
    r[RX01]=0x20002;
    if(!stopped(a,end) || r[RX01]!=0x20002) return stop(a);
    r[RX23]=0x20002;
    if(!stopped(a,end) || r[RX23]!=0x20002) return stop(a);
    /* No host interrupt consumer is present during passive discovery. */
    if(r[MCU_MASK] || !rings_match(a) || r[TX+3] || r[CMD+3] ||
       r[RX+3] || r[RAW+3] || !stopped(a,end)) return stop(a);
    /* 36-bit extension with zero high nibbles, 16-byte descriptors,
     * burst 3, writeback, multi-DMA mode 2 and little-endian FIFO. */
    uint32_t flags=(r[GLB]&~0xc00u)|0x44001875u;
    barrier();
    r[GLB]=flags;
    barrier();
    if(!soc1_axi_owned(a) || (r[GLB]&~10u)!=flags || !live(a)) return stop(a);
    return 0;
}

static int wait_done(struct soc1_axi *a,volatile uint32_t *d,uint64_t end) {
    for(unsigned i=0;i<1000000;i++) {
        if(clock_us(a)>=end || !soc1_axi_owned(a)) return stop(a);
        if(d[1]&DONE) { barrier(); return 0; }
    }
    return stop(a);
}
static int transmit(struct soc1_axi *a,int command,int data,const uint8_t *buf,size_t n,uint64_t end) {
    if(!buf || n<64 || n>2112 || buf[7]!=(data?3:2) ||
       !live(a) || clock_us(a)>=end) return stop(a);
    unsigned *index=command?&a->cmd:&a->tx;
    unsigned off=(command?CMDDATA:TXDATA)+*index*STRIDE;
    volatile uint32_t *d=(volatile uint32_t *)(a->pool+(command?CMDD:0)+*index*16);
    if(!(d[1]&DONE)) return stop(a);
    memcpy(a->pool+off,buf,n);
    d[0]=a->physical+off; d[2]=d[3]=0;
    barrier();
    d[1]=LAST|((uint32_t)n<<16);
    barrier();
    if(!live(a)) return stop(a);
    *index=(*index+1)%COUNT;
    a->pdma[(command?CMD:TX)+2]=*index;
    barrier();
    return wait_done(a,d,end);
}
static int submit(void *p,int data,const uint8_t *buf,size_t n,uint64_t end) {
    return transmit(p,0,data,buf,n,end);
}
int soc1_axi_command(struct soc1_axi *a,const uint8_t *buf,size_t n,uint64_t end) {
    if(!a || !buf || n<64 || n>2112 || (size_t)(buf[0]+256*buf[1])!=n ||
       buf[2] || buf[3]!=128 || buf[5]!=160 || buf[37]!=160 ||
       (size_t)(buf[32]+256*buf[33])!=n-32) return -1;
    return transmit(a,1,0,buf,n,end);
}
int soc1_event_pending(struct soc1_axi *a) {
    if(!a || !live(a)) return -1;
    unsigned idx=(a->rx+1)%EVENTS;
    volatile uint32_t *d=(volatile uint32_t *)(a->pool+RXD+idx*16);
    return !!(d[1]&DONE);
}
int soc1_axi_event(struct soc1_axi *a,uint8_t *buf,size_t capacity,uint64_t end) {
    if(!a || !buf || !live(a)) return -1;
    unsigned idx=(a->rx+1)%EVENTS,off=RXDATA+idx*STRIDE;
    volatile uint32_t *d=(volatile uint32_t *)(a->pool+RXD+idx*16);
    if(wait_done(a,d,end)) return -1;
    uint32_t control=d[1];
    size_t n=(control>>16)&0x3fff;
    if(!live(a) || d[0]!=a->physical+off || d[2] || n>STRIDE || n<28 ||
       n>capacity || control!=(DONE|LAST|((uint32_t)n<<16))) return stop(a);
    memcpy(buf,a->pool+off,n);
    if(!live(a)) return stop(a);
    d[3]=0;
    barrier();
    d[1]=STRIDE<<16;
    barrier();
    a->rx=idx;
    a->pdma[RX+2]=idx;
    barrier();
    return (int)n;
}
static int result(void *p,uint8_t *buf,size_t n,uint64_t end) {
    uint8_t frame[28];
    if(!buf || n!=12 || soc1_axi_event(p,frame,sizeof frame,end)!=28) return stop(p);
    memcpy(buf,frame+16,12);
    return 12;
}
int soc1_axi_valid(const struct soc1_axi *a) {
    if(!a || a->bound || a->prepared || a->poisoned || !a->pool || !a->pdma ||
       ((uintptr_t)a->pool&15) || ((uintptr_t)a->pdma&3) ||
       a->register_bytes<0x588 || a->bytes!=0x300000 || !a->physical ||
       (a->physical&4095) || a->physical>UINT32_MAX-(0x300000-1) ||
       !a->now || !a->owned) return 0;
    return 1;
}
int soc1_axi_prepare(struct soc1_axi *a,struct soc1_hif *h) {
    if(!h || !soc1_axi_valid(a) || !soc1_axi_owned(a) ||
       (a->pdma[0x208/4]&15u)) return -1;
    for(unsigned i=0;i<COUNT;i++) {
        volatile uint32_t *t=(volatile uint32_t *)(a->pool+i*16);
        volatile uint32_t *r=(volatile uint32_t *)(a->pool+RXD+i*16);
        t[0]=t[2]=t[3]=0; t[1]=DONE;
        volatile uint32_t *c=(volatile uint32_t *)(a->pool+CMDD+i*16);
        c[0]=c[2]=c[3]=0; c[1]=DONE;
        volatile uint32_t *raw=(volatile uint32_t *)(a->pool+RAWDESC+i*16);
        raw[0]=a->physical+RAWDATA+i*BUFSIZE;
        raw[1]=BUFSIZE<<16;raw[2]=raw[3]=0;
        if(i>=EVENTS) continue;
        r[0]=a->physical+RXDATA+i*STRIDE; r[2]=r[3]=0; r[1]=STRIDE<<16;
    }
    barrier();
    a->cmd=a->tx=0; a->raw=COUNT-1; a->rx=EVENTS-1; a->prepared=1;
    *h=(struct soc1_hif){a,submit,result,clock_us,0};
    return 0;
}

/* The hardware TX3 ring and gen4m software TX4/5 extension indexes
 * must all address the low 4 GiB. Never clear a previous owner’s state. */
int soc1_axi_bind(struct soc1_axi *a) {
    if (!a || !a->prepared || a->poisoned || a->bound || !soc1_axi_owned(a)) return -1;
    volatile uint32_t *r=a->pdma;
    if ((r[0x208/4]&15) || r[0x53c/4] || r[0x50c/4] || r[0x510/4] || r[0x514/4] || r[0x580/4] || r[0x584/4]) return -1;
    for (unsigned i=0;i<4;i++) if (r[TX+i] || r[RX+i] || r[CMD+i] || r[RAW+i]) return -1;
    barrier();
    r[TX]=a->physical;
    r[TX+2]=0;
    r[TX+1]=COUNT;
    r[CMD]=a->physical+CMDD;
    r[CMD+2]=0;
    r[CMD+1]=COUNT;
    r[RAW]=a->physical+RAWDESC;
    r[RAW+2]=COUNT-1;
    r[RAW+1]=COUNT;
    r[RX]=a->physical+RXD;
    r[RX+2]=EVENTS-1;
    r[RX+1]=EVENTS;
    barrier();
    if (!soc1_axi_owned(a) || (r[0x208/4]&15) || r[TX]!=a->physical ||
        r[RAW]!=a->physical+RAWDESC || r[RAW+1]!=COUNT || r[RAW+2]!=COUNT-1 ||
        r[CMD]!=a->physical+CMDD || r[CMD+1]!=COUNT || r[CMD+2] ||
        r[TX+1]!=COUNT || r[TX+2] || r[RX]!=a->physical+RXD ||
        r[RX+1]!=EVENTS || r[RX+2]!=EVENTS-1) return stop(a);
    a->bound=1;
    return 0;
}

int soc1_axi_receive(struct soc1_axi *a,uint8_t *buf,size_t capacity) {
    if(!a || !buf || capacity<BUFSIZE || !live(a)) return -1;
    unsigned idx=(a->raw+1)%COUNT,off=RAWDATA+idx*BUFSIZE;
    volatile uint32_t *d=(volatile uint32_t *)(a->pool+RAWDESC+idx*16);
    if(!(d[1]&DONE)) return 0;
    barrier();
    uint32_t control=d[1],n=(control>>16)&0x3fff;
    if(!live(a) || d[0]!=a->physical+off || d[2] || n>BUFSIZE || n<16 ||
       control!=(DONE|LAST|(n<<16))) return stop(a);
    memcpy(buf,a->pool+off,n);
    if(!live(a)) return stop(a);
    d[3]=0;
    barrier();
    d[1]=BUFSIZE<<16;
    barrier();
    a->raw=idx;
    a->pdma[RAW+2]=idx;
    barrier();
    return (int)n;
}
