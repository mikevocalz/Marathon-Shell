#include "ccci-stream.h"
#include <string.h>

/* Layout documented by r1metal docs/hardware/modem.md and MediaTek's
 * Apache-2.0 ccci_fsd. Implemented here from that description. */
enum { MORE = 1u << 31, REPLY = 0xffff0000u };

static uint32_t get(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(v >> 8 * i);
}
static size_t padded(size_t n) { return (n + 3) & ~(size_t)3; }

int ccci_read(struct ccci_reader *r, uint32_t channel, const uint8_t *p, size_t n,
              struct ccci_request *out) {
    if (!r || !p || !out || n < CCCI_HEADER || n > CCCI_FRAGMENT || get(p + 4) != n ||
        (get(p + 8) & 0xffff) != channel || get(p + 12) >= CCCI_SLOTS) return -1;
    unsigned slot = get(p + 12);
    uint8_t *data = r->data[slot];
    size_t body = n - CCCI_HEADER, have = r->have[slot];
    r->have[slot] = 0;
    if (body > CCCI_REQUEST - have) return -1;
    memcpy(data + have, p + CCCI_HEADER, body);
    have += body;
    if (get(p) & MORE) {
        r->have[slot] = have;
        return 0;
    }
    struct ccci_request q = {.channel = channel, .slot = slot, .operation = get(p + 16)};
    if (have < 4 || (q.count = get(data)) > CCCI_PARAMETERS) return -1;
    size_t at = 4;
    for (unsigned i = 0; i < q.count; i++) {
        if (have - at < 4) return -1;
        uint32_t size = get(data + at);
        at += 4;
        if (size > have - at) return -1;
        q.value[i] = (struct ccci_value){data + at, size};
        /* The last parameter may come without its padding. */
        at = padded(size) > have - at ? have : at + padded(size);
    }
    *out = q;
    return 1;
}

/* Copy the part of [at, at+n) of the encoded body that src covers. */
static void overlay(uint8_t *out, size_t at, size_t n, size_t start, const uint8_t *src, size_t size) {
    size_t from = start > at ? start : at, to = start + size < at + n ? start + size : at + n;
    if (from < to) memcpy(out + (from - at), src + (from - start), to - from);
}

int ccci_reply(const struct ccci_request *q, const struct ccci_value *v, unsigned count,
               unsigned part, uint8_t out[CCCI_FRAGMENT]) {
    if (!q || (!v && count) || count > CCCI_PARAMETERS || !out) return -1;
    size_t total = 4;
    for (unsigned i = 0; i < count; i++) {
        if ((!v[i].bytes && v[i].size) || v[i].size > CCCI_REQUEST || padded(v[i].size) + 4 > CCCI_REQUEST - total)
            return -1;
        total += 4 + padded(v[i].size);
    }
    size_t at = (size_t)part * CCCI_BODY;
    if (at >= total) return 0;
    size_t n = total - at < CCCI_BODY ? total - at : CCCI_BODY;
    memset(out, 0, CCCI_HEADER + n);
    put(out, at + n < total ? MORE : 0);
    put(out + 4, (uint32_t)(CCCI_HEADER + n));
    put(out + 8, q->channel + 1);
    put(out + 12, q->slot);
    put(out + 16, q->operation | REPLY);
    uint8_t word[4];
    put(word, count);
    overlay(out + CCCI_HEADER, at, n, 0, word, 4);
    size_t start = 4;
    for (unsigned i = 0; i < count; i++) {
        put(word, v[i].size);
        overlay(out + CCCI_HEADER, at, n, start, word, 4);
        overlay(out + CCCI_HEADER, at, n, start + 4, v[i].bytes, v[i].size);
        start += 4 + padded(v[i].size);
    }
    return (int)(CCCI_HEADER + n);
}
