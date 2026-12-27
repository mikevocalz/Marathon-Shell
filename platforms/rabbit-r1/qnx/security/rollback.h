// SPDX-License-Identifier: MIT
#ifndef R1_ROLLBACK_H
#define R1_ROLLBACK_H
#include "boot_verify.h"

// Only a trusted board service may provide these operations. Return 1 for
// success. advance must be atomic, durable and reject a stale expected floor.
struct r1_counter {
    void *context;
    int (*read)(void *, uint64_t *);
    int (*advance)(void *, uint64_t expected, uint64_t next);
};

struct r1_candidate {
    const void          *image;
    size_t               size;
    const unsigned char *signature;
    size_t               sig_size;
    uint64_t             release;
};

enum r1_phase {
    R1_INSTALL,
    R1_BOOT,
    R1_CONFIRM
};

// CONFIRM is restricted to the authenticated health service for the running
// slot. Never advance during staging, trial boot or a failed health check.
static inline int r1_check_release(const struct r1_candidate *candidate,
                                   const struct r1_counter *counter, EVP_PKEY *key,
                                   uint32_t revision, enum r1_phase phase, int healthy) {
    uint64_t floor = 0, observed = 0;
    if (!candidate || !counter || !counter->read || counter->read(counter->context, &floor) != 1)
        return 0;
    const uint64_t next = candidate->release;
    if (!r1_verify_boot(candidate->image, candidate->size, candidate->signature,
                        candidate->sig_size, key, revision, next, floor))
        return 0;
    switch (phase) {
        case R1_INSTALL: return next > floor;
        case R1_BOOT: return 1;
        case R1_CONFIRM:
            if (healthy != 1)
                return 0;
            if (next == floor)
                return 1;
            return counter->advance && counter->advance(counter->context, floor, next) == 1 &&
                counter->read(counter->context, &observed) == 1 && observed == next;
    }
    return 0;
}
#endif
