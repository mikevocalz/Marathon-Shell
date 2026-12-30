#ifndef MARATHON_STP_LINK_H
#define MARATHON_STP_LINK_H
#include "btif.h"

/* Full-duplex STP over the BTIF byte port, for everything after the ROM
 * patch: WMT control on channel 4 and Bluetooth HCI on channel 0.
 *
 * One thread owns a link. stp_link_poll moves bytes, never sleeps and never
 * waits for the peer. The port and its grant must outlive the link. */
enum {
    STP_BT       = 0,
    STP_GPS      = 2,
    STP_WMT      = 4,
    STP_FAULT    = 5,
    STP_CHANNELS = 8,
    STP_WINDOW   = 7,
    STP_PAYLOAD  = 2048,
    STP_FRAME    = STP_PAYLOAD + 6,
    STP_RETRY_US = 180000,
    STP_RETRIES  = 10
};
enum stp_mode {
    STP_MANDATORY,
    STP_FULL
};
enum stp_error {
    STP_OK,
    STP_PORT_LOST,
    STP_PEER_SILENT,
    STP_FIRMWARE_FAULT
};

struct stp_slot {
    uint16_t bytes;
    uint8_t  channel, data[STP_PAYLOAD];
};
struct stp_link {
    struct btif_port *port;
    /* Payload is valid only during the call. The callback may call
     * stp_link_send, but not stp_link_poll. */
    void (*deliver)(void *, unsigned channel, const uint8_t *, size_t);
    void           *context;
    enum stp_mode   mode;
    enum stp_error  error;
    char            fault[129]; /* Firmware's own words when error is STP_FIRMWARE_FAULT. */

    struct stp_slot slot[STP_CHANNELS]; /* Indexed by sequence number. */
    uint8_t         oldest, next, end;  /* Unacknowledged, unsent, free. */
    uint8_t         ack, ack_due, resync_due;
    unsigned        retries;
    uint64_t        retry_at; /* 0 while nothing is outstanding. */

    uint8_t         wire[STP_FRAME];
    size_t          wire_bytes, wire_sent;
    uint8_t         wire_data;

    unsigned        state, expected, crc;
    uint8_t         header[4], payload[STP_PAYLOAD];
    size_t          want, have;
    struct {
        unsigned rejected, repeated, resent;
    } count;
};

int stp_link_open(struct stp_link *, struct btif_port *,
                  void (*)(void *, unsigned, const uint8_t *, size_t), void *);
/* Restart both sequence spaces. Only legal with nothing in flight. */
int stp_link_mode(struct stp_link *, enum stp_mode);
/* 0 queued, 1 window full and nothing taken, -1 rejected or link down. */
int stp_link_send(struct stp_link *, unsigned channel, const uint8_t *, size_t);
/* 1 moved bytes, 0 idle, -1 link down. See error. */
int stp_link_poll(struct stp_link *);
int stp_link_idle(const struct stp_link *);
#endif
