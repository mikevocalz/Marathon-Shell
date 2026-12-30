#include "conn-link.h"
#include <string.h>

enum { COMMAND = 1, EVENT = 2, COMMAND_US = 2000000, CALIBRATION_US = 5000000 };

static void arrived(void *ctx, unsigned channel, const uint8_t *p, size_t n) {
    struct soc1_conn *c = ctx;
    if (channel == STP_BT) {
        if (c->bluetooth) c->bluetooth(c->bluetooth_context, p, n);
        return;
    }
    /* Coexistence notices (0x16) and other unrequested events are dropped. */
    if (channel != STP_WMT || n < 4 || n > sizeof c->event || p[0] != EVENT ||
        !c->waiting || p[1] != c->waiting) return;
    memcpy(c->event, p, n);
    c->event_bytes = n;
    c->waiting = 0;
}

static uint64_t now(struct soc1_conn *c) { return c->link.port->now(c->link.port->base); }

/* Pump until done() or the deadline. Idle turns give the CPU away. */
static int pump(struct soc1_conn *c, int (*done)(struct soc1_conn *), uint64_t end) {
    while (!done(c)) {
        int moved = stp_link_poll(&c->link);
        if (moved < 0 || now(c) >= end) return -1;
        if (!moved && c->delay_us(c->delay_context, 1000)) return -1;
    }
    return 0;
}
static int answered(struct soc1_conn *c) { return !c->waiting; }
static int drained(struct soc1_conn *c) { return stp_link_idle(&c->link); }

int soc1_conn_command(struct soc1_conn *c, const uint8_t *cmd, size_t n, uint8_t *out,
                      size_t capacity, uint64_t end) {
    if (!c || c->link.error || !c->delay_us || c->waiting || !cmd || n < 5 || cmd[0] != COMMAND ||
        !cmd[1] || cmd[2] + 256u * cmd[3] != n - 4) return -1;
    c->waiting = cmd[1];
    c->event_bytes = 0;
    int queued = 1;
    while (queued == 1) {
        queued = stp_link_send(&c->link, STP_WMT, cmd, n);
        if (queued == 1 && (stp_link_poll(&c->link) < 0 || now(c) >= end)) break;
    }
    if (queued || pump(c, answered, end)) {
        c->waiting = 0;
        return -1;
    }
    if (out) memcpy(out, c->event, c->event_bytes < capacity ? c->event_bytes : capacity);
    return (int)c->event_bytes;
}

static uint64_t sooner(struct soc1_conn *c, unsigned us, uint64_t end) {
    uint64_t t = now(c);
    return t < end && end - t > us ? t + us : end;
}

static int expect(struct soc1_conn *c, const char *step, const uint8_t *cmd, size_t n,
                  const uint8_t *reply, size_t bytes, unsigned us, uint64_t end) {
    uint8_t event[64];
    c->step = step;
    int got = soc1_conn_command(c, cmd, n, event, sizeof event, sooner(c, us, end));
    return got == (int)bytes && !memcmp(event, reply, bytes) ? 0 : -1;
}
#define EXPECT(c, step, us, end, cmd, reply) \
    expect(c, step, cmd, sizeof cmd, reply, sizeof reply, us, end)

/* Rabbit wmt_ic_soc.c mtk_wcn_soc_sw_init with the option bits that
 * platform/mt6765.c selects. Left out: the LTE filter tables, which matter
 * only with the modem up, and the coexistence ratios, all zero in stock use. */
int soc1_conn_start(struct soc1_conn *c, struct btif_port *port,
                    int (*delay_us)(void *, unsigned), void *ctx, uint64_t end) {
    static const uint8_t query[] = {1,4,1,0,4}, stock[] = {2,4,6,0,0,4,0x11,0,0,0},
        set[] = {1,4,5,0,3,0xdb,0x0e,0x68,1}, is_set[] = {2,4,2,0,0,3},
        full[] = {2,4,6,0,0,4,0xdb,0x0e,0x68,1},
        chip[] = {1,2,5,0,0x11,0x65,0x67,0,0}, chip_ok[] = {2,2,1,0,0},
        radio_die[] = {1,2,1,0,0x12},
        calibrate[] = {1,0x14,1,0,1}, calibrated[] = {2,0x14,2,0,0,1},
        strap[] = {1,5,2,0,2,2}, strapped[] = {2,5,2,0,0,2};
    if (!c || !delay_us) return -1;
    memset(c, 0, sizeof *c);
    c->step = "open";
    if (stp_link_open(&c->link, port, arrived, c)) return -1;
    c->delay_us = delay_us;
    c->delay_context = ctx;
    if (EXPECT(c, "query STP", COMMAND_US, end, query, stock) ||
        EXPECT(c, "set STP", COMMAND_US, end, set, is_set)) return -1;
    c->step = "full mode";
    if (pump(c, drained, end) || stp_link_mode(&c->link, STP_FULL)) return -1;
    for (unsigned i = 0; i < 10; i++) if (delay_us(ctx, 1000)) return -1;
    if (EXPECT(c, "confirm STP", COMMAND_US, end, query, full) ||
        EXPECT(c, "set chip", COMMAND_US, end, chip, chip_ok)) return -1;
    /* The reply's length field counts an identity that is not always sent. */
    uint8_t event[64];
    c->step = "find radio die";
    if (soc1_conn_command(c, radio_die, sizeof radio_die, event, sizeof event,
                          sooner(c, COMMAND_US, end)) < 5 || event[4]) return -1;
    if (EXPECT(c, "calibrate", CALIBRATION_US, end, calibrate, calibrated) ||
        EXPECT(c, "strap", COMMAND_US, end, strap, strapped)) return -1;
    c->step = NULL;
    c->ready = 1;
    return 0;
}

int soc1_conn_bluetooth(struct soc1_conn *c, int on, uint64_t end) {
    if (!c || !c->ready || (on != 0 && on != 1)) return -1;
    const uint8_t cmd[] = {1,6,2,0,0,(uint8_t)on};
    static const uint8_t ok[] = {2,6,1,0,0};
    if (EXPECT(c, on ? "Bluetooth on" : "Bluetooth off", COMMAND_US, end, cmd, ok)) return -1;
    c->step = NULL;
    return 0;
}
