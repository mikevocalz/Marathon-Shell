#pragma once
#include "discovery.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static _Alignas(16) uint8_t pool[0x300000];
static uint32_t wifi[0x100000 / 4];
#define BASE 0xbe000000u
#define PDMA (wifi + 0x4000 / 4)
static unsigned tx, rx, cmd, clock_ticks;
static int      fault, dual, tail_byte;
static int      enable(void *p, uint64_t end) {
    assert(p == wifi && end > clock_ticks && PDMA[0x330 / 4] == BASE &&
           PDMA[0x410 / 4] == BASE + 4096);
    assert(wifi[0x6010 / 4] == 0xfffe0000u && (wifi[0x601c / 4] & 0x0fff0fffu) == 0x180001);
    assert(wifi[0x6020 / 4] == 0x0fff0003u && !wifi[0x60d0 / 4]);
    for (unsigned i = 1; i < 15; i++)
        assert(!wifi[0x6020 / 4 + i]);
    if (fault == 2)
        return -1;
    assert(!(PDMA[0x208 / 4] & 15));
    if (fault == 17)
        PDMA[0x204 / 4] = 1;
    if (fault == 18)
        PDMA[0x300 / 4] = 1;
    if (fault == 19)
        PDMA[0x330 / 4] += 4;
    if (fault == 20)
        PDMA[0x1f0 / 4] = 4;
    if (fault == 21)
        wifi[0x7000 / 4] = 1;
    if (fault == 22)
        PDMA[0x53c / 4] = 1;
    return 0;
}
static uint8_t *event(unsigned n) {
    uint32_t *d = (uint32_t *)(pool + 4096 + rx * 16);
    assert(d[1] == 2304u << 16);
    uint8_t *b = pool + (d[0] - BASE);
    memset(b, 0, n);
    d[1]  = 0xc0000000u | (n << 16);
    rx    = (rx + 1) % 16;
    b[0]  = n;
    b[3]  = 224;
    b[16] = n - 16;
    b[19] = 224;
    return b;
}
static void firmware(uint8_t *packet) {
    uint8_t *p = packet + 64;
    if (!cmd || cmd == 3) {
        assert(packet[36] == 0x8a && !packet[38]);
        uint8_t *b = event(128);
        b[20]      = 0xec;
        b[21]      = packet[39];
        b[28]      = 4;
        b[32]      = 5;
        b[36]      = 20;
        b[40]      = 0x65;
        b[41]      = 0x67;
        b[60]      = 6;
        b[64]      = 24;
        b[68]      = 1;
        b[92]      = 7;
        b[96]      = 8;
        b[100]     = 2;
        b[105]     = (fault == 9 && cmd == 3) ? 8 : 9;
        b[108]     = 8;
        b[112]     = 12;
        b[116]     = 1;
        b[118]     = fault == 4 ? 0 : 1;
        b[120]     = 1;
    } else if (cmd == 1) {
        assert(packet[36] == 15 && packet[38] == 1);
        assert(p[0] == 'U' && p[1] == 'S' && p[8] == 2 && p[9] == dual);
        assert(p[12] == 1 && p[16] == 2 && p[20] == 6 && p[24] == 2);
        if (dual)
            assert(p[28] == 36 && p[32] == 10);
    } else if (cmd == 2) {
        assert(packet[36] == 0x48 && packet[38] == 1 && packet[0] == 64 && packet[1] == 8);
        assert(p[0] == 1 && p[1] == 8 && p[4] == 2 && p[9] == 9 && p[10] == 'U' && p[11] == 'S');
        assert(p[240] == dual && p[2047] == tail_byte);
    } else if (cmd == 4) {
        assert(packet[36] == 17 && !p[0] && p[1] == 1 && !p[2] && p[4] == 2 && p[9] == 9);
    } else {
        assert(cmd == 5 && packet[36] == 3 && p[159] == 2 + dual);
        assert(!p[2] && !p[5] && p[161] == 1 && p[163] == 6);
        uint8_t *b    = event(48);
        b[20]         = 13;
        b[28]         = p[0];
        b[32]         = p[159];
        uint32_t *d   = (uint32_t *)(pool + 0x140000);
        uint8_t  *raw = pool + (d[0] - BASE);
        memset(raw, 0, 56);
        raw[0]  = 56;
        raw[2]  = 1;
        raw[3]  = 224;
        raw[5]  = 6;
        raw[16] = 128;
        raw[32] = 2;
        raw[53] = 2;
        raw[54] = 'Q';
        raw[55] = 'A';
        d[1]    = 0xc0380000;
    }
}
static uint64_t step(void *p) {
    assert(p == wifi);
    if (PDMA[0x338 / 4] != tx) {
        uint32_t *d = (uint32_t *)(pool + tx * 16);
        uint8_t  *b = pool + (d[0] - BASE);
        if (b[36]) {
            uint8_t *e = event(28);
            e[20]      = 1;
            e[21]      = b[39];
            if (b[36] == 2) {
                assert(!b[64]); /* Calibrate now. Nothing later asks for it. */
                wifi[0xc1140 / 4] = 6;
            }
        }
        d[1] |= 0x80000000u;
        tx++;
    }
    if (PDMA[0x3f8 / 4] != cmd) {
        uint32_t *d = (uint32_t *)(pool + (PDMA[0x3f0 / 4] - BASE) + cmd * 16);
        firmware(pool + (d[0] - BASE));
        d[1] |= 0x80000000u;
        cmd++;
    }
    return ++clock_ticks;
}
