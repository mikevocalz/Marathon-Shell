#pragma once
#include "scan-service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static _Alignas(16) uint8_t pool[0x300000];
static uint32_t              regs[0x4000 / 4];
static unsigned              dual;
static struct scan_endpoint *cancel;
static unsigned              ticks, tx, rx, fault, stream, remaining, pending_token;
static void                  announce(unsigned k, uint8_t id) {
    uint32_t *d = (uint32_t *)(pool + 0x140000 + (k % 256) * 16);
    assert(d[1] == 0x10000000);
    uint8_t *p = pool + (d[0] - 0xbe000000u);
    memset(p, 0, 55);
    p[0]  = 55;
    p[2]  = 1;
    p[3]  = 224;
    p[5]  = dual ? (id == 1 ? 36 : id == 2 ? 165 : 44) : 6;
    p[6]  = 24;
    p[16] = 128;
    p[32] = 2;
    p[37] = id;
    p[53] = 1;
    p[54] = id;
    d[1]  = 0xc0370000;
}
static int owns(void *ctx) {
    return ctx == regs;
}
static void reply(uint8_t token) {
    uint32_t *r = (uint32_t *)(pool + 4096 + rx * 16);
    assert(r[1] == 2304u << 16);
    uint8_t *p = pool + (r[0] - 0xbe000000u);
    memset(p, 0, 504);
    p[0]  = 248;
    p[1]  = 1;
    p[3]  = 224;
    p[16] = 232;
    p[17] = 1;
    p[19] = 224;
    p[20] = 13;
    p[28] = token;
    p[32] = fault == 1 ? 2 : fault ? 4 : dual ? 33 : 3;
    r[1]  = 0xc1f80000u;
    rx    = (rx + 1) % 16;
}
static uint64_t step(void *ctx) {
    assert(ctx == regs);
    if (regs[0x3f8 / 4] != tx) {
        uint32_t *d = (uint32_t *)(pool + (regs[0x3f0 / 4] - 0xbe000000u) + tx * 16);
        uint8_t  *b = pool + (d[0] - 0xbe000000u);
        assert(d[1] == 0x44e40000 && b[36] == 3 && b[38] == 1 && b[39] == (uint8_t)(tx + 1));
        b += 64;
        if (dual) {
            assert(!b[2] && !b[5] && b[159] == 32 && b[826] == 1);
            assert(b[160] == 1 && b[161] == 1 && b[188] == 2 && b[189] == 36);
            assert(b[830] == 2 && b[831] == 165 && !b[832] && !b[833]);
        } else
            assert(!b[2] && !b[5] && b[7] == 1 && b[158] == 4 && b[159] == 3 && b[161] == 1 &&
                   b[163] == 6 && b[165] == 11 && !b[224] && !b[225]);
        reply(b[0] - 1);
        if (stream) {
            pending_token = b[0];
            remaining     = 300;
        } else
            reply(b[0]);
        d[1] |= 0x80000000u;
        tx = (tx + 1) % 256;
    }
    return ++ticks;
}
static int wait_for_dma(void *ctx, unsigned us) {
    assert(ctx == regs && us && us <= 1000 && remaining);
    if (cancel && remaining == 150)
        scan_abandon(cancel);
    announce(regs[0x408 / 4] + 1, remaining % 3 + 1);
    if (!--remaining)
        reply(pending_token);
    return 0;
}
