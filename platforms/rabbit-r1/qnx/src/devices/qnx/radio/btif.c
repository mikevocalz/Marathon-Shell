#include "btif.h"
enum { DATA_READY = 1, TX_THRESHOLD = 32, TX_EMPTY = 64 };

/* Rabbit's btif_plat.c hal_btif_hw_init. Without the handshake nothing
 * stops the controller overrunning the 8-byte receive FIFO between polls. */
int btif_prepare(volatile uint32_t *r) {
    enum { IER=4/4, FIFO=8/4, LCR=0x0c/4, SLEEP=0x48/4, DMA=0x4c/4, LEVELS=0x60/4, HANDSHAKE=0x6c/4,
           CLEAR=6, TX_HALF_RX_ONE=0x18 };
    if (!r || r[HANDSHAKE]==UINT32_MAX) return -1;
    r[IER]=0;
    r[DMA]&=~3u;
    r[LCR]=0;
    r[SLEEP]&=~1u;
    r[HANDSHAKE]|=1;
    r[FIFO]=CLEAR;
    r[FIFO]=0;
    r[LEVELS]=TX_HALF_RX_ONE;
#ifdef __aarch64__
    __asm__ volatile("dsb osh" ::: "memory");
#endif
    return (r[HANDSHAKE]&1) && (r[LEVELS]&0xff)==TX_HALF_RX_ONE && !(r[DMA]&3) && !(r[IER]&3) ? 0 : -1;
}

static uint64_t tick(void *ctx) {
    struct btif_port *port = ctx;
    return port->now(port->base);
}

static int send_bytes(void *ctx, const uint8_t *src, size_t n, uint64_t deadline) {
    struct btif_port *p = ctx;
    while (tick(p) < deadline) {
        uint32_t status = p->status(p->base);
        if (status == UINT32_MAX || (status & DATA_READY)) return -1;
        size_t room = (status & TX_EMPTY) ? 16 : (status & TX_THRESHOLD) ? 8 : 0;
        if (!room) continue;
        if (n > room) n = room;
        for (size_t i = 0; i < n; ++i) p->put(p->base, src[i]);
        return (int)n;
    }
    return -1;
}

static int read_bytes(void *ctx, uint8_t *dst, size_t n, uint64_t deadline) {
    struct btif_port *p = ctx;
    size_t count = 0;
    while (count < n && tick(p) < deadline) {
        uint32_t status = p->status(p->base);
        if (status == UINT32_MAX) return -1;
        if (status & DATA_READY) dst[count++] = p->get(p->base);
        else if (count) break;
    }
    return (int)count;
}

int btif_reset_pio(struct btif_port *p, uint64_t end) {
    if (!p || !p->base || !p->status || !p->put || !p->get || !p->now) return -1;
    struct btif_stream stream = {p, send_bytes, read_bytes, tick};
    return btif_wmt_reset(&stream, end);
}

int btif_patch_pio(struct btif_port *p, const struct firmware_blob *file, uint64_t end) {
    if (!p || !p->base || !p->status || !p->put || !p->get || !p->now) return -1;
    struct btif_stream stream = {p, send_bytes, read_bytes, tick};
    int result = btif_download(&stream, file, end);
    if (result) return result;
    while (tick(p) < end) {
        uint32_t state = p->status(p->base);
        if (state == UINT32_MAX) break;
        if (state & TX_EMPTY) return 0;
    }
    return -7;
}

#if defined(__QNXNTO__) && defined(__aarch64__)
#include <time.h>
#include <sys/mman.h>
static uint32_t load32(void *base, size_t offset) {
    uint32_t value = ((volatile uint32_t *)base)[offset / 4];
    __asm__ volatile("dmb osh" ::: "memory");
    return value;
}
static uint32_t status32(void *base) { return load32(base, 0x14); }
static uint8_t get8(void *base) {
    uint8_t byte = *(volatile uint8_t *)base;
    __asm__ volatile("dmb osh" ::: "memory");
    return byte;
}
static void put8(void *base, uint8_t value) {
    *(volatile uint8_t *)base = value;
    __asm__ volatile("dsb osh" ::: "memory");
}
static uint64_t monotonic_us(void *base) {
    (void)base;
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return UINT64_MAX;
    return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
int btif_bind_mapped(struct btif_port *out, void *base, size_t size, uint64_t end) {
    if (!out) return -1;
    *out = (struct btif_port){0};
    if (!base || base == MAP_FAILED || ((uintptr_t)base & 4095) || size != 4096 ||
        monotonic_us(base) >= end || (load32(base, 4) & 3) ||
        (load32(base, 0x4c) & 3) || load32(base, 0x0c) ||
        (load32(base, 0x48) & 1)) return -1;
    if (monotonic_us(base) >= end) return -1;
    *out = (struct btif_port){base, status32, put8, get8, monotonic_us};
    return 0;
}
int btif_patch_mapped(void *base, size_t size, const struct firmware_blob *file, uint64_t end) {
    struct btif_port p;
    if (btif_bind_mapped(&p, base, size, end)) return -1;
    return btif_patch_pio(&p, file, end);
}
#endif
