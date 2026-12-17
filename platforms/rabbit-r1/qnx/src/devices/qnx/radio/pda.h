#ifndef MARATHON_PDA_H
#define MARATHON_PDA_H
#include "stage.h"
/* One exclusive, initialized WMT link. Both callbacks return the byte
 * count or a negative error and must enforce the same monotonic deadline.
 * A failed attempt requires a fresh link, never resume a partial download. */
struct wmt_link {
    void *context;
    int (*send)(void *, const uint8_t *, size_t, int raw, uint64_t deadline);
    int (*receive)(void *, uint8_t *, size_t, uint64_t deadline);
    uint64_t (*now)(void *);
};
int send_soc1_patch(const struct wmt_link *, const struct firmware_blob *, uint64_t deadline);
#endif
