#ifndef MARATHON_LINK_STATE_H
#define MARATHON_LINK_STATE_H
#include <stdint.h>
enum wlan_state { WLAN_UNKNOWN, WLAN_MISSING, WLAN_DOWN, WLAN_WAIT, WLAN_ADDRESS };
struct link_status { unsigned wifi, usable; };
/* IPv4 in host byte order. An address does not prove internet access. */
static inline int usable_ipv4(uint32_t ip) {
    return (ip>>24)!=0 && (ip>>24)!=127 && (ip>>16)!=0xa9fe && (ip>>24)<224;
}
static inline void link_sample(struct link_status *s,int wlan,int up,int running,
                               int loopback,uint32_t ip) {
    int routable=up && running && !loopback && usable_ipv4(ip);
    if(routable) s->usable=1;
    if(!wlan || loopback) return;
    unsigned state=routable?WLAN_ADDRESS:up?WLAN_WAIT:WLAN_DOWN;
    if(state>s->wifi) s->wifi=state;
}
struct clock_policy {uint64_t next; int was_up;};
static inline int sync_due(struct clock_policy *p,int up,uint64_t now) {
    if(!up) { p->was_up=0; return 0; }
    if(!p->was_up) { p->was_up=1; p->next=now; }
    return now>=p->next;
}
static inline unsigned read_link(uint64_t raw,uint64_t now) {
    uint64_t at=raw>>3;
    unsigned status=raw&7;
    if(at>now || now-at>6 || status>WLAN_ADDRESS) return WLAN_UNKNOWN;
    return status;
}
#endif
