#pragma once
/* A model of the controller's side of the BTIF link after its WMT reset:
 * STP peer, WMT command handling and a small Bluetooth controller. It keeps
 * its own framing code so a mistake in stp-link.c cannot cancel itself out. */
#include "bt-hci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum chip_fault {
    CHIP_GOOD,
    CHIP_MUTE,
    CHIP_BAD_STATUS,
    CHIP_NO_CALIBRATION,
    CHIP_ASSERTS
};
struct chip {
    uint64_t        us;
    enum chip_fault fault;
    int             full;
    uint8_t         in[STP_FRAME];
    unsigned        have;
    uint8_t         out[1 << 17]; /* Bytes on their way to the host. */
    unsigned        head, tail;
    uint8_t         sent[8][STP_FRAME]; /* Kept until the host acknowledges. */
    unsigned        sent_bytes[8], oldest, next, expected, resync, hold;
    unsigned        drop_every, corrupt_every, frames, bytes_seen; /* Host to chip. */
    unsigned        lose_every, replies;                           /* Chip to host. */
    unsigned        accepted, calibrations, switched, bt_on;
    unsigned        fifo;       /* Bytes the host has put since a poll. */
    uint8_t         address[6]; /* Least significant byte first. */
    void (*data)(struct chip *, const uint8_t *, unsigned);
};

static unsigned chip_crc(const uint8_t *p, unsigned n) {
    unsigned c = 0;
    for (unsigned i = 0; i < n; i++)
        for (unsigned b = 0; b < 8; b++) {
            unsigned bit = (c ^ p[i] >> b) & 1;
            c >>= 1;
            if (bit)
                c ^= 0xa001;
        }
    return c;
}
static void chip_put(struct chip *c, const uint8_t *p, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        c->out[c->head++ % sizeof c->out] = p[i];
        assert(c->head - c->tail < sizeof c->out);
    }
}
static void chip_ack(struct chip *c) {
    uint8_t a = (uint8_t)(0x80 | ((c->expected + 7) & 7));
    chip_put(c, (uint8_t[]){a, 0, 0, a}, 4);
}
static void chip_send(struct chip *c, unsigned channel, const uint8_t *p, unsigned n) {
    if (c->fault == CHIP_MUTE)
        return;
    assert(((c->next - c->oldest) & 7) < 7);
    uint8_t *f = c->sent[c->full ? c->next : 0];
    f[0]       = c->full ? (uint8_t)(0x80 | c->next << 3 | ((c->expected + 7) & 7)) : 0x80;
    f[1]       = (uint8_t)(channel << 4 | n >> 8);
    f[2]       = (uint8_t)n;
    f[3]       = c->full ? (uint8_t)(f[0] + f[1] + f[2]) : 0;
    memcpy(f + 4, p, n);
    unsigned crc = c->full ? chip_crc(p, n) : 0;
    f[4 + n]     = (uint8_t)crc;
    f[5 + n]     = (uint8_t)(crc >> 8);
    if (c->full) {
        c->sent_bytes[c->next] = n + 6;
        c->next                = (c->next + 1) & 7;
        if (c->lose_every && ++c->replies % c->lose_every == 0)
            return;
    }
    chip_put(c, f, n + 6);
}
/* The controller's own retransmit timer. */
static void chip_retry(struct chip *c) {
    if (c->oldest == c->next)
        return;
    chip_put(c, (uint8_t[]){0x7f, 0x7f, 0x7f, 0x7f}, 4);
    for (unsigned s = c->oldest; s != c->next; s = (s + 1) & 7)
        chip_put(c, c->sent[s], c->sent_bytes[s]);
}
static void chip_wmt(struct chip *c, const uint8_t *p, unsigned n) {
#define IS(...)  (n == sizeof((uint8_t[]){__VA_ARGS__}) && !memcmp(p, (uint8_t[]){__VA_ARGS__}, n))
#define SAY(...) chip_send(c, STP_WMT, (uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}))
    if (IS(1, 4, 1, 0, 4)) {
        if (c->full)
            SAY(2, 4, 6, 0, 0, 4, 0xdb, 0x0e, 0x68, 1);
        else
            SAY(2, 4, 6, 0, 0, 4, 0x11, 0, 0, 0);
    } else if (IS(1, 4, 5, 0, 3, 0xdb, 0x0e, 0x68, 1)) {
        assert(!c->full);
        SAY(2, 4, 2, 0, 0, 3);
        c->switched = 1;
    } else if (IS(1, 2, 5, 0, 0x11, 0x65, 0x67, 0, 0)) {
        assert(c->full);
        SAY(2, 0x16, 1, 0, 0); /* An unrequested coexistence notice. */
        SAY(2, 2, 1, 0, c->fault == CHIP_BAD_STATUS);
    } else if (IS(1, 2, 1, 0, 0x12))
        SAY(2, 2, 5, 0, 0);
    else if (IS(1, 0x14, 1, 0, 1)) {
        if (c->fault == CHIP_ASSERTS) {
            chip_send(c, STP_FAULT, (const uint8_t *)"assert@rf.c 7\n", 14);
            return;
        }
        if (c->fault == CHIP_NO_CALIBRATION)
            return;
        c->calibrations++;
        SAY(2, 0x14, 2, 0, 0, 1);
    } else if (IS(1, 5, 2, 0, 2, 2))
        SAY(2, 5, 2, 0, 0, 2);
    else if (IS(1, 6, 2, 0, 0, 0) || IS(1, 6, 2, 0, 0, 1)) {
        c->bt_on = p[5];
        SAY(2, 6, 1, 0, 0);
    } else
        assert(!"unknown WMT command");
}
static void chip_bt(struct chip *c, const uint8_t *p, unsigned n) {
    static const uint8_t rom[6] = {0x01, 0x63, 0x76, 0x46, 0x00, 0x00};
    assert(c->bt_on);
    if (c->data && p[0] == H4_ACL) {
        c->data(c, p, n);
        return;
    }
    if (p[0] != H4_COMMAND)
        return;
    unsigned op    = p[1] + 256u * p[2];
    uint8_t  e[13] = {H4_EVENT, 0x0e, 4, 1, p[1], p[2], 0};
    assert(n == 4u + p[3]);
    if (op == 0x0c03)
        memcpy(c->address, rom, 6);
    if (op == 0xfc1a)
        memcpy(c->address, p + 4, 6);
    if (op == 0x1009) {
        e[2] = 10;
        memcpy(e + 7, c->address, 6);
    }
    /* Split some events across STP frames. The channel is a byte stream. */
    unsigned bytes = 3u + e[2];
    if (c->accepted % 2)
        chip_send(c, STP_BT, e, bytes);
    else {
        chip_send(c, STP_BT, e, 2);
        chip_send(c, STP_BT, e + 2, bytes - 2);
    }
}
static void chip_frame(struct chip *c) {
    const uint8_t *f = c->in;
    unsigned       n = (f[1] & 15u) << 8 | f[2], ack = f[0] & 7, seq = f[0] >> 3 & 7;
    if (c->fault == CHIP_MUTE)
        return;
    if (c->full) {
        while (c->oldest != c->next && ((ack - c->oldest) & 7) < ((c->next - c->oldest) & 7))
            c->oldest = (c->oldest + 1) & 7;
        if (!n)
            return;
        c->frames++;
        if (c->drop_every && c->frames % c->drop_every == 0)
            return;
        if (chip_crc(f + 4, n) != (f[4 + n] | (unsigned)f[5 + n] << 8))
            return;
        if (seq != c->expected) {
            chip_ack(c);
            return;
        }
        c->expected = (c->expected + 1) & 7;
        chip_ack(c);
    } else
        assert(f[0] == 0x80 && !f[3] && !f[4 + n] && !f[5 + n]);
    c->accepted++;
    unsigned channel = f[1] >> 4;
    assert(channel == STP_WMT || channel == STP_BT);
    (channel == STP_WMT ? chip_wmt : chip_bt)(c, f + 4, n);
}
static void chip_byte(struct chip *c, uint8_t b) {
    if (c->corrupt_every && c->full && ++c->bytes_seen % c->corrupt_every == 0)
        b ^= 0x10;
    if (c->resync) { /* Deaf after a bad header until four 0x7f arrive. */
        c->hold = b == 0x7f ? c->hold + 1 : 0;
        if (c->hold == 4)
            c->resync = c->hold = c->have = 0;
        return;
    }
    if (!c->have && (b & 0xc0) != 0x80)
        return;
    c->in[c->have++] = b;
    if (c->have < 4)
        return;
    unsigned n = (c->in[1] & 15u) << 8 | c->in[2];
    if (c->have == 4 && c->full && (uint8_t)(c->in[0] + c->in[1] + c->in[2]) != c->in[3]) {
        c->resync = 1;
        return;
    }
    if (c->have < 4 + n + (n ? 2 : 0))
        return;
    c->have = 0;
    chip_frame(c);
}

static uint32_t chip_status(void *ctx) {
    struct chip *c = ctx;
    c->us++;
    if (c->us % 200000 == 0)
        chip_retry(c);
    if (c->switched && c->head == c->tail) {
        c->switched = 0;
        c->full     = 1;
        c->oldest = c->next = c->expected = 0;
    }
    c->fifo = 0;
    return (c->head != c->tail) | (c->us % 3 ? 32u : 64u);
}
static void chip_take(void *ctx, uint8_t b) {
    struct chip *c = ctx;
    /* Eight free bytes at the threshold, sixteen only when empty. */
    assert(++c->fifo <= (c->us % 3 ? 8u : 16u));
    chip_byte(c, b);
}
static uint8_t chip_give(void *ctx) {
    struct chip *c = ctx;
    assert(c->head != c->tail);
    return c->out[c->tail++ % sizeof c->out];
}
static inline uint64_t chip_now(void *ctx) {
    return ((struct chip *)ctx)->us;
}
static int chip_wait(void *ctx, unsigned us) {
    struct chip *c = ctx;
    for (unsigned i = 0; i < us; i += 1000) {
        c->us += 1000;
        if (c->us % 200000 < 1000)
            chip_retry(c);
    }
    return 0;
}
