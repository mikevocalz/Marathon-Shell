#ifndef MARATHON_STP_H
#define MARATHON_STP_H
#include "pda.h"
/* Exclusive BTIF stream during mandatory-mode patch download. Callbacks
 * may make partial progress and must return by the monotonic deadline. */
struct btif_stream {
    void *context;
    int (*write)(void *, const uint8_t *, size_t, uint64_t);
    int (*read)(void *, uint8_t *, size_t, uint64_t);
    uint64_t (*now)(void *);
};
int btif_wmt_reset(struct btif_stream *, uint64_t);
int btif_download(struct btif_stream *, const struct firmware_blob *, uint64_t);
#endif
