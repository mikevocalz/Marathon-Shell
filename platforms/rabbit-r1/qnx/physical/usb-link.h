#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include "usb-restart.h"
/* Single writer per field. UI grants expire even if its process dies.
 * A generation identifies a single uninterrupted UI authorization. */
struct r1_usb_link {
    _Atomic uint64_t permit, seen;
    _Atomic unsigned state, request;
};
#define R1_LINK_PATH "/marathon-usb-v1"
#define R1_LINK_TTL 250u
static inline unsigned r1_usb_generation(uint64_t permit,uint64_t ms) {
    uint64_t when=permit>>16;
    return when<=ms && ms-when<R1_LINK_TTL?(unsigned)(permit&65535u):0;
}
static inline enum r1_link r1_link_read(struct r1_usb_link *l,uint64_t ms,unsigned generation) {
    uint64_t seen=atomic_load(&l->seen);
    if(!seen || seen>ms || ms-seen>=1000) return LINK_BUSY;
    unsigned request=atomic_load(&l->request);
    if(generation && generation==request &&
       r1_usb_generation(atomic_load(&l->permit),ms)==generation) return LINK_REQUEST;
    unsigned state=atomic_load(&l->state);
    return state<=LINK_READY?(enum r1_link)state:LINK_BUSY;
}
