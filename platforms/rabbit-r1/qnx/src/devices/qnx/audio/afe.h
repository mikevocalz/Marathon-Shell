#pragma once
#include "sound.h"

/* Single leased MT6765 audio front end. Both routes require a prepared,
 * pinned ring and a live audio domain. Never unpin a quarantined ring. */
struct r1_afe {
    struct sound *io;
    int (*delay_us)(void *,unsigned);
    struct { unsigned reg; uint32_t mask,old; } changes[32];
    unsigned count;
    int running,quarantined;
};
int r1_afe_start(struct r1_afe *,const struct r1_stream *);
int r1_afe_stop(struct r1_afe *);
