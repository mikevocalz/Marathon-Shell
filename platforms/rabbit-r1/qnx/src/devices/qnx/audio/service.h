#pragma once
#include "afe.h"
#include "codec.h"
#include "endpoint.h"
/* io.owned covers an exclusive, powered AFE and the pinned DMA mapping.
 * codec.clocks only controls the analog pathway under that lease. */
struct r1_audio_service {
    struct r1_codec codec;
    struct r1_afe afe;
    struct r1_stream stream;
    struct audio_endpoint *endpoint;
    uint32_t physical,bytes;
    int16_t *dma;
    uint64_t (*clock_us)(void *);
    void (*cutoff)(void *);
    uint64_t seen,last_progress,played;
    unsigned kind,volume;
    int failed;
};
int r1_audio_step(struct r1_audio_service *);
int r1_audio_end(struct r1_audio_service *);
