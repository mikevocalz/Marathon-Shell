#ifndef MARATHON_LTE_SESSION_H
#define MARATHON_LTE_SESSION_H
#include <stddef.h>
#include <stdint.h>

/* One LTE data connection over the modem's AT channel, from the moment the
 * channel opens. Nothing here powers the modem or touches a register. One
 * thread, no blocking. Times are monotonic milliseconds. */
enum lte_state {
    LTE_WAITING,
    LTE_SETUP,
    LTE_SIM,
    LTE_IDLE,
    LTE_SEARCHING,
    LTE_CONNECTING,
    LTE_ONLINE,
    LTE_LEAVING,
    LTE_BACKOFF,
    LTE_NO_SIM,
    LTE_LOCKED,
    LTE_FAILED
};
struct lte_link {
    unsigned interface; /* ccmni number. */
    char     ipv4[16], ipv6[48], dns[2][48];
    unsigned mtu;
};
struct lte_session {
    int (*write)(void *, const char *, size_t); /* All or nothing. 0 on success. */
    void           *context;
    enum lte_state  state;
    struct lte_link link;  /* Complete only in LTE_ONLINE. */
    unsigned        error; /* Last +CME ERROR. */
    int             wanted;
    char            apn[101];
    /* Private. */
    char     line[512], network_apn[101];
    size_t   line_bytes;
    int      overlong, busy, step, tries, registered, activated, interface_id, context_id, kind, up;
    uint64_t now, limit, until, wait;
};
int lte_open(struct lte_session *, int (*write)(void *, const char *, size_t), void *,
             uint64_t now);
/* Take mobile data up or down. A null or empty APN uses the network's own. */
int lte_want(struct lte_session *, int on, const char *apn);
/* Bytes from the modem, then the clock. Call the second at least every 100 ms. */
void           lte_receive(struct lte_session *, const char *, size_t, uint64_t now);
enum lte_state lte_tick(struct lte_session *, uint64_t now);
#endif
