#ifndef MARATHON_CONN_LINK_H
#define MARATHON_CONN_LINK_H
#include "stp-link.h"

/* The radio controller after its ROM patch and WMT reset. Holds the BTIF
 * port for as long as Bluetooth is wanted. Wi-Fi traffic uses AXI and does
 * not pass through here, so the two can run on separate threads. */
struct soc1_conn {
    struct stp_link link;
    void (*bluetooth)(void *, const uint8_t *, size_t);
    void *bluetooth_context;
    int (*delay_us)(void *, unsigned);
    void       *delay_context;
    uint8_t     event[64];
    size_t      event_bytes;
    uint8_t     waiting;
    int         ready;
    const char *step; /* The step in progress, or the one that failed. */
};
/* Switch STP to full mode, identify the chip and run RF calibration, which
 * took about one second on a real R1. Deadline is monotonic us. Wi-Fi and
 * Bluetooth both depend on this. */
int soc1_conn_start(struct soc1_conn *, struct btif_port *, int (*delay_us)(void *, unsigned),
                    void *, uint64_t deadline);
/* Send one WMT command and wait for its event. Returns the event size. */
int soc1_conn_command(struct soc1_conn *, const uint8_t *, size_t, uint8_t *, size_t,
                      uint64_t deadline);
int soc1_conn_bluetooth(struct soc1_conn *, int on, uint64_t deadline);
#endif
