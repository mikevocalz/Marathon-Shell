#ifndef MARATHON_BT_HCI_H
#define MARATHON_BT_HCI_H
#include "conn-link.h"

/* Splits a byte stream into whole H4 packets. */
enum {
    H4_COMMAND = 1,
    H4_ACL     = 2,
    H4_SCO     = 3,
    H4_EVENT   = 4,
    H4_PACKET  = STP_PAYLOAD
};
struct h4_stream {
    uint8_t packet[H4_PACKET];
    size_t  have, want;
};
/* Uses bytes until one packet is whole. Returns the count used, with *whole
 * set to the packet size when ready, or -1 on a type that cannot come next. */
int h4_take(struct h4_stream *, unsigned types, const uint8_t *, size_t, size_t *whole);

struct soc1_bt {
    struct soc1_conn *conn;
    struct h4_stream  in;
    void (*packet)(void *, const uint8_t *, size_t); /* Whole H4 packets. */
    void    *context;
    uint8_t  reply[32];
    size_t   reply_bytes;
    unsigned waiting, lost;
    uint8_t  address[6]; /* As displayed, most significant byte first. */
    int      on;
};
/* Turn the function on, reset it and program address, if one is given. The
 * controller otherwise reports the same ROM address on every R1. */
int soc1_bt_open(struct soc1_bt *, struct soc1_conn *, const uint8_t address[6], uint64_t deadline);
/* One H4 packet from the host stack. 0 queued, 1 try again, -1 refused. */
int soc1_bt_send(struct soc1_bt *, const uint8_t *, size_t);
int soc1_bt_reset(struct soc1_bt *, uint64_t deadline);
int soc1_bt_close(struct soc1_bt *, uint64_t deadline);
int soc1_bt_address_valid(const uint8_t[6]);
#endif
