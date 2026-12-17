#include "stp.h"
#include <string.h>

static uint64_t clock_now(void *ctx) {
    struct btif_stream *s = ctx;
    return s->now(s->context);
}

static int transfer(struct btif_stream *s, const uint8_t *out, uint8_t *in,
                    size_t size, uint64_t deadline) {
    size_t offset = 0;
    while (offset < size && clock_now(s) < deadline) {
        size_t left = size - offset;
        int n = out ? s->write(s->context, out + offset, left, deadline)
                    : s->read(s->context, in + offset, left, deadline);
        if (n <= 0 || (size_t)n > left) return -1;
        offset += (size_t)n;
    }
    return offset == size && clock_now(s) < deadline ? (int)size : -1;
}

/* Rabbit common_main/core/stp_core.c, BTIF mandatory mode. WMT is
 * task 4. The raw PDA header and patch bypass STP framing entirely. */
static int send_packet(void *ctx, const uint8_t *p, size_t n, int raw, uint64_t end) {
    if (raw) return transfer(ctx, p, NULL, n, end);
    if (n != 21 && n != 5) return -1;
    uint8_t frame[27] = {0x80, 0x40, (uint8_t)n, 0};
    memcpy(frame + 4, p, n);
    return transfer(ctx, frame, NULL, n + 6, end) < 0 ? -1 : (int)n;
}

static int receive_ack(void *ctx, uint8_t *p, size_t n, uint64_t end) {
    uint8_t frame[11];
    const uint8_t header[] = {0x80, 0x40, 5, 0};
    if (n != 5 || transfer(ctx, NULL, frame, sizeof frame, end) < 0 ||
        memcmp(frame, header, sizeof header) || frame[9] || frame[10]) return -1;
    memcpy(p, frame + 4, n);
    return (int)n;
}

int btif_download(struct btif_stream *s, const struct firmware_blob *file, uint64_t end) {
    if (!s || !s->read || !s->write || !s->now) return -1;
    const struct wmt_link link = {s, send_packet, receive_ack, clock_now};
    return send_soc1_patch(&link, file, end);
}

/* Rabbit wmt_ic_soc.c, init_table_3. Reset the patched connectivity
 * controller, and require its own complete event before proceeding. */
int btif_wmt_reset(struct btif_stream *s, uint64_t end) {
    static const uint8_t command[] = {1,7,1,0,4};
    static const uint8_t expected[] = {2,7,1,0,0};
    uint8_t response[sizeof expected];
    if (!s || !s->read || !s->write || !s->now ||
        send_packet(s,command,sizeof command,0,end)!=(int)sizeof command ||
        receive_ack(s,response,sizeof response,end)!=(int)sizeof response ||
        memcmp(response,expected,sizeof expected)) return -1;
    return 0;
}
