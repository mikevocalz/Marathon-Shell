#include "usb-link.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct r1_usb_link link={0};
    assert(r1_link_read(&link,1000,0)==LINK_BUSY);
    atomic_store(&link.seen,1000);
    atomic_store(&link.state,LINK_READY);
    atomic_store(&link.permit,(1000ull<<16)|9);
    assert(r1_usb_generation(link.permit,999)==0);
    assert(r1_link_read(&link,1000,9)==LINK_READY);
    atomic_store(&link.request,9);
    assert(r1_link_read(&link,1001,0)==LINK_READY);
    assert(r1_link_read(&link,1001,8)==LINK_READY);
    assert(r1_link_read(&link,1249,9)==LINK_REQUEST);
    assert(r1_link_read(&link,1250,9)==LINK_READY);
    atomic_store(&link.permit,0);
    assert(r1_link_read(&link,1020,9)==LINK_READY);
    assert(r1_link_read(&link,2000,0)==LINK_BUSY);
    assert(r1_link_read(&link,999,0)==LINK_BUSY);
    atomic_store(&link.state,LINK_REQUEST);
    assert(r1_link_read(&link,1000,0)==LINK_BUSY);
    puts("PASS USB service stale heartbeat, cancellation, expiry and generation checks");
}
