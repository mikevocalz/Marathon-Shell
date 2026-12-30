#include "stp-link.h"
#include <string.h>

/* Wire format, from Rabbit's stp_core.c and cross-checked against the
 * MT6789 CONNSYS driver Marathon ships for the Zinwa P26:
 *   0x80 | seq<<3 | ack,  channel<<4 | len>>8,  len,  sum of the first three
 *   payload, CRC-16/ARC of the payload, low byte first
 * Mandatory mode sends zero for the sum and CRC and does not acknowledge.
 * A zero-length frame carries only an acknowledgement. */
enum { SYNC, CHANNEL, LENGTH, SUM, DATA, CRC_LOW, CRC_HIGH, LOST };
enum { DATA_READY = 1, TX_THRESHOLD = 32, TX_EMPTY = 64, POLL_BYTES = 4096 };

static unsigned after(unsigned seq) { return (seq + 1) & 7; }
static unsigned distance(unsigned from, unsigned to) { return (to - from) & 7; }

static unsigned crc16(const uint8_t *p, size_t n) {
    unsigned crc = 0;
    while (n--) {
        crc ^= *p++;
        for (unsigned i = 0; i < 8; i++) crc = crc & 1 ? (crc >> 1) ^ 0xa001 : crc >> 1;
    }
    return crc;
}

static int down(struct stp_link *l, enum stp_error why) {
    if (l->error == STP_OK) l->error = why;
    return -1;
}

static void restart(struct stp_link *l) {
    l->oldest = l->next = l->end = 0;
    l->ack = 7;
    l->ack_due = l->resync_due = 0;
    l->retries = 0;
    l->retry_at = 0;
    l->wire_bytes = l->wire_sent = 0;
    l->state = SYNC;
    l->expected = 0;
}

int stp_link_open(struct stp_link *l, struct btif_port *port,
                  void (*deliver)(void *, unsigned, const uint8_t *, size_t), void *ctx) {
    if (!l || !port || !port->base || !port->status || !port->put || !port->get ||
        !port->now || !deliver) return -1;
    memset(l, 0, sizeof *l);
    l->port = port;
    l->deliver = deliver;
    l->context = ctx;
    restart(l);
    return 0;
}

int stp_link_idle(const struct stp_link *l) {
    return l->oldest == l->end && l->wire_sent == l->wire_bytes && !l->ack_due &&
           !l->resync_due && l->state == SYNC;
}

int stp_link_mode(struct stp_link *l, enum stp_mode mode) {
    if (!l || l->error || !stp_link_idle(l) || (mode != STP_MANDATORY && mode != STP_FULL))
        return -1;
    restart(l);
    l->mode = mode;
    return 0;
}

int stp_link_send(struct stp_link *l, unsigned channel, const uint8_t *data, size_t n) {
    if (!l || l->error || !data || !n || n > STP_PAYLOAD || channel >= STP_CHANNELS) return -1;
    if (distance(l->oldest, l->end) == STP_WINDOW) return 1;
    struct stp_slot *s = &l->slot[l->end];
    s->bytes = (uint16_t)n;
    s->channel = (uint8_t)channel;
    memcpy(s->data, data, n);
    l->end = (uint8_t)after(l->end);
    return 0;
}

static void header(uint8_t *p, unsigned seq, unsigned ack, unsigned channel, size_t n, int full) {
    p[0] = (uint8_t)(0x80 | seq << 3 | ack);
    p[1] = (uint8_t)(channel << 4 | n >> 8);
    p[2] = (uint8_t)n;
    p[3] = full ? (uint8_t)(p[0] + p[1] + p[2]) : 0;
}

/* Choose the next frame. A frame is copied out whole, so an acknowledgement
 * that frees its slot part way through cannot change bytes being sent. */
static int load(struct stp_link *l) {
    l->wire_sent = l->wire_bytes = 0;
    l->wire_data = 0;
    if (l->resync_due) {
        memset(l->wire, 0x7f, 4);
        l->resync_due = 0;
        l->wire_bytes = 4;
        return 1;
    }
    if (l->next != l->end) {
        const struct stp_slot *s = &l->slot[l->next];
        int full = l->mode == STP_FULL;
        unsigned crc = full ? crc16(s->data, s->bytes) : 0;
        header(l->wire, full ? l->next : 0, full ? l->ack : 0, s->channel, s->bytes, full);
        memcpy(l->wire + 4, s->data, s->bytes);
        l->wire[4 + s->bytes] = (uint8_t)crc;
        l->wire[5 + s->bytes] = (uint8_t)(crc >> 8);
        l->wire_bytes = s->bytes + 6u;
        l->wire_data = 1;
        l->ack_due = 0;
        l->next = (uint8_t)after(l->next);
        return 1;
    }
    if (l->ack_due) {
        header(l->wire, 0, l->ack, 0, 0, 1);
        l->ack_due = 0;
        l->wire_bytes = 4;
        return 1;
    }
    return 0;
}

static void acknowledged(struct stp_link *l, unsigned ack) {
    unsigned freed = distance(l->oldest, after(ack));
    /* Everything up to ack. Ignore a number we have not sent. */
    if (!freed || freed > distance(l->oldest, l->end)) return;
    if (distance(l->oldest, l->next) < freed) l->next = (uint8_t)after(ack);
    l->oldest = (uint8_t)after(ack);
    l->retries = 0;
    l->retry_at = l->oldest == l->next ? 0 : l->port->now(l->port->base) + STP_RETRY_US;
}

static void hand_over(struct stp_link *l) {
    unsigned channel = l->header[1] >> 4 & 7;
    if (channel == STP_FAULT) {
        size_t n = l->want < sizeof l->fault - 1 ? l->want : sizeof l->fault - 1;
        for (size_t i = 0; i < n; i++)
            l->fault[i] = l->payload[i] >= 32 && l->payload[i] < 127 ? (char)l->payload[i] : ' ';
        l->fault[n] = 0;
        down(l, STP_FIRMWARE_FAULT);
        return;
    }
    l->deliver(l->context, channel, l->payload, l->want);
}

static void complete(struct stp_link *l) {
    if (l->mode == STP_MANDATORY) {
        if (l->want) hand_over(l);
        return;
    }
    if (l->want && crc16(l->payload, l->want) != l->crc) {
        l->count.rejected++;
        return; /* No acknowledgement: the peer sends it again. */
    }
    acknowledged(l, l->header[0] & 7);
    if (!l->want) return;
    l->ack_due = 1;
    if ((l->header[0] >> 3 & 7u) != l->expected) {
        l->count.repeated++;
        return;
    }
    l->ack = (uint8_t)l->expected;
    l->expected = after(l->expected);
    hand_over(l);
}

static void receive(struct stp_link *l, uint8_t b) {
    switch (l->state) {
    case SYNC: /* 0x7f and 0x55 are legal idle bytes between frames. */
        if ((b & 0xc0) == 0x80) { l->header[0] = b; l->state = CHANNEL; }
        break;
    case CHANNEL: l->header[1] = b; l->state = LENGTH; break;
    case LENGTH: l->header[2] = b; l->state = SUM; break;
    case SUM: {
        const uint8_t *h = l->header;
        l->want = (h[1] & 15u) << 8 | h[2];
        l->have = 0;
        if (l->want > STP_PAYLOAD ||
            (l->mode == STP_FULL && b != (uint8_t)(h[0] + h[1] + h[2]))) {
            l->count.rejected++;
            l->state = l->mode == STP_FULL ? LOST : SYNC;
            break;
        }
        l->state = l->want ? DATA : SYNC;
        if (!l->want) complete(l);
        break;
    }
    case DATA:
        l->payload[l->have++] = b;
        if (l->have == l->want) l->state = CRC_LOW;
        break;
    case CRC_LOW: l->crc = b; l->state = CRC_HIGH; break;
    case CRC_HIGH:
        l->crc |= (unsigned)b << 8;
        l->state = SYNC;
        complete(l);
        break;
    case LOST: /* After a bad header only four 0x7f in a row are trusted. */
        l->have = b == 0x7f ? l->have + 1 : 0;
        if (l->have == 4) l->state = SYNC;
        break;
    }
}

int stp_link_poll(struct stp_link *l) {
    if (!l || l->error) return -1;
    struct btif_port *p = l->port;
    int moved = 0;
    for (unsigned budget = POLL_BYTES; budget; budget--) {
        uint32_t status = p->status(p->base);
        if (status == UINT32_MAX) return down(l, STP_PORT_LOST);
        if (status & DATA_READY) {
            receive(l, p->get(p->base));
            moved = 1;
            if (l->error) return -1;
            continue;
        }
        /* THRE means half empty, not empty. Sixteen bytes at that point
         * silently loses some of them. */
        size_t room = status & TX_EMPTY ? 16 : status & TX_THRESHOLD ? 8 : 0;
        if (!room || (l->wire_sent == l->wire_bytes && !load(l))) break;
        while (room-- && l->wire_sent < l->wire_bytes) p->put(p->base, l->wire[l->wire_sent++]);
        moved = 1;
        if (l->wire_sent < l->wire_bytes || !l->wire_data) continue;
        if (l->mode == STP_MANDATORY) l->oldest = l->next;
        else if (l->oldest != l->next) l->retry_at = p->now(p->base) + STP_RETRY_US;
    }
    if (l->retry_at && l->wire_sent == l->wire_bytes && p->now(p->base) >= l->retry_at) {
        if (++l->retries > STP_RETRIES) return down(l, STP_PEER_SILENT);
        l->count.resent += distance(l->oldest, l->next);
        l->next = l->oldest;
        l->resync_due = 1;
        l->retry_at = 0;
        moved = 1;
    }
    return moved;
}
