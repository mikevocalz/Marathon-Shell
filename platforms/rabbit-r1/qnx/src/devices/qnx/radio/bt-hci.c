#include "bt-hci.h"
#include <string.h>

enum { RESET = 0x0c03, READ_ADDRESS = 0x1009, SET_ADDRESS = 0xfc1a, REPLY_US = 2000000 };

static size_t header_bytes(uint8_t type) {
    return type == H4_ACL ? 5 : type == H4_COMMAND || type == H4_SCO ? 4 : type == H4_EVENT ? 3 : 0;
}
static size_t body_bytes(const uint8_t *p) {
    return p[0] == H4_ACL ? p[3] + 256u * p[4] : p[0] == H4_EVENT ? p[2] : p[3];
}

int h4_take(struct h4_stream *s, unsigned types, const uint8_t *p, size_t n, size_t *whole) {
    size_t used = 0;
    *whole = 0;
    while (used < n) {
        if (!s->have) {
            size_t head = header_bytes(p[used]);
            if (!head || !(types & 1u << p[used])) return -1;
            s->want = head;
        }
        size_t take = s->want - s->have < n - used ? s->want - s->have : n - used;
        memcpy(s->packet + s->have, p + used, take);
        s->have += take;
        used += take;
        if (s->have < s->want) break;
        if (s->want == header_bytes(s->packet[0])) {
            size_t body = body_bytes(s->packet);
            if (body > sizeof s->packet - s->have) return -1;
            s->want += body;
            if (body) continue;
        }
        *whole = s->have;
        s->have = 0;
        break;
    }
    return (int)used;
}

static void arrived(void *ctx, const uint8_t *p, size_t n) {
    struct soc1_bt *b = ctx;
    while (n) {
        size_t whole;
        int used = h4_take(&b->in, 1u << H4_EVENT | 1u << H4_ACL | 1u << H4_SCO, p, n, &whole);
        if (used < 0) { /* Framing is gone. Look for the next type byte. */
            b->in.have = 0;
            b->lost++;
            p++, n--;
            continue;
        }
        p += used;
        n -= (size_t)used;
        if (!whole) continue;
        const uint8_t *e = b->in.packet;
        /* Command complete for our own request: 04 0e len credits opcode. */
        if (b->waiting && whole >= 7 && e[0] == H4_EVENT && e[1] == 0x0e &&
            e[4] + 256u * e[5] == b->waiting) {
            b->reply_bytes = whole < sizeof b->reply ? whole : sizeof b->reply;
            memcpy(b->reply, e, b->reply_bytes);
            b->waiting = 0;
        } else if (!b->waiting && b->packet) b->packet(b->context, e, whole);
    }
}

static int request(struct soc1_bt *b, unsigned opcode, const uint8_t *body, size_t n, uint64_t end) {
    struct stp_link *l = &b->conn->link;
    struct btif_port *port = l->port;
    uint8_t cmd[16] = {H4_COMMAND, (uint8_t)opcode, (uint8_t)(opcode >> 8), (uint8_t)n};
    if (n > sizeof cmd - 4 || b->waiting) return -1;
    if (n) memcpy(cmd + 4, body, n);
    uint64_t t = port->now(port->base);
    if (t >= end) return -1;
    if (end - t > REPLY_US) end = t + REPLY_US;
    b->waiting = opcode;
    b->reply_bytes = 0;
    int queued = 1;
    while (queued || b->waiting) {
        if (queued) queued = stp_link_send(l, STP_BT, cmd, 4 + n);
        int moved = queued < 0 ? -1 : stp_link_poll(l);
        if (moved < 0 || port->now(port->base) >= end ||
            (!moved && b->conn->delay_us(b->conn->delay_context, 1000))) {
            b->waiting = 0;
            return -1;
        }
    }
    return b->reply_bytes >= 7 && !b->reply[6] ? 0 : -1;
}

int soc1_bt_address_valid(const uint8_t a[6]) {
    /* The MT6765 ROM default. It is also in unprogrammed factory records. */
    static const uint8_t rom[6] = {0x00,0x00,0x46,0x76,0x63,0x01};
    unsigned any = 0;
    for (unsigned i = 0; i < 6; i++) any |= a[i];
    return any && !(a[0] & 1) && memcmp(a, rom, 6);
}

int soc1_bt_reset(struct soc1_bt *b, uint64_t end) {
    if (!b || !b->on || request(b, RESET, NULL, 0, end)) return -1;
    if (soc1_bt_address_valid(b->address)) {
        uint8_t wire[6];
        for (unsigned i = 0; i < 6; i++) wire[i] = b->address[5 - i];
        if (request(b, SET_ADDRESS, wire, 6, end)) return -1;
    }
    uint8_t wanted[6];
    memcpy(wanted, b->address, 6);
    if (request(b, READ_ADDRESS, NULL, 0, end) || b->reply_bytes != 13) return -1;
    for (unsigned i = 0; i < 6; i++) b->address[i] = b->reply[12 - i];
    return soc1_bt_address_valid(wanted) && memcmp(wanted, b->address, 6) ? -1 : 0;
}

int soc1_bt_open(struct soc1_bt *b, struct soc1_conn *c, const uint8_t address[6], uint64_t end) {
    if (!b || b->on || !c || !c->ready || c->bluetooth ||
        (address && !soc1_bt_address_valid(address))) return -1;
    b->conn = c;
    b->in.have = 0;
    b->waiting = b->lost = 0;
    memset(b->address, 0, 6);
    if (address) memcpy(b->address, address, 6);
    c->bluetooth_context = b;
    c->bluetooth = arrived;
    if (!soc1_conn_bluetooth(c, 1, end)) {
        b->on = 1;
        if (!soc1_bt_reset(b, end)) return 0;
        soc1_conn_bluetooth(c, 0, end);
        b->on = 0;
    }
    c->bluetooth = NULL;
    return -1;
}

int soc1_bt_send(struct soc1_bt *b, const uint8_t *p, size_t n) {
    if (!b || !b->on || b->waiting || !p || n < 4 || n > H4_PACKET || p[0] == H4_EVENT ||
        !header_bytes(p[0]) || n < header_bytes(p[0]) || n != header_bytes(p[0]) + body_bytes(p))
        return -1;
    return stp_link_send(&b->conn->link, STP_BT, p, n);
}

int soc1_bt_close(struct soc1_bt *b, uint64_t end) {
    if (!b) return -1;
    int rc = -1;
    if (b->on) {
        b->on = 0;
        /* A dead link cannot answer, so skip the command but still detach. */
        if (!b->conn->link.error) rc = soc1_conn_bluetooth(b->conn, 0, end);
    }
    if (b->conn) {
        b->conn->bluetooth = NULL;
        b->conn->bluetooth_context = NULL;
    }
    return rc;
}
