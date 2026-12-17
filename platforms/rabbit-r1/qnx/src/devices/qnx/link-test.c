#include "link-state.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct link_status s={WLAN_MISSING,0};
    link_sample(&s,0,1,1,1,0x7f000001);
    assert(s.wifi==WLAN_MISSING && !s.usable);
    link_sample(&s,1,0,0,0,0xc0a80001);
    assert(s.wifi==WLAN_DOWN && !s.usable);
    link_sample(&s,1,1,1,0,0xa9fe0001);
    assert(s.wifi==WLAN_WAIT && !s.usable);
    link_sample(&s,0,1,1,0,0x0a000001);
    assert(s.wifi==WLAN_WAIT && s.usable);
    link_sample(&s,1,1,1,0,0xc0a80001);
    link_sample(&s,1,1,1,0,0);
    assert(s.wifi==WLAN_ADDRESS && s.usable);
    assert(!usable_ipv4(0xffffffff) && !usable_ipv4(0xe0000001));
    struct clock_policy p={0};
    assert(!sync_due(&p,0,0) && sync_due(&p,1,2));
    p.next=3602;
    assert(!sync_due(&p,1,3601) && sync_due(&p,1,3602));
    p.next=3692;
    assert(!sync_due(&p,1,3603) && !sync_due(&p,0,3604) && sync_due(&p,1,3606));
    assert(read_link((15u<<3)|4,16)==4 && !read_link(123,14) &&
           !read_link(123,24) && !read_link(127,16));
    puts("PASS wlan0 state, independent wired link, loopback, invalid IPs, stale samples, first connection, reconnect and hourly clock");
}
