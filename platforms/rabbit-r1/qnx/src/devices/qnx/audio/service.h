#pragma once
#include "afe.h"
#include "codec.h"
#include "endpoint.h"
#include "pcm-channel.h"
/* io.owned covers an exclusive, powered AFE and the pinned DMA mapping.
 * codec.clocks only controls the analog pathway under that lease. */
struct r1_audio_service {
    struct r1_codec        codec;
    struct r1_afe          afe;
    struct r1_stream       stream;
    struct audio_endpoint *endpoint;
    struct pcm_channel    *app; /* Optional. Without it R1_STREAM is refused. */
    uint32_t               physical, bytes;
    int16_t               *dma;
    uint64_t (*clock_us)(void *);
    void (*cutoff)(void *);
    uint64_t seen, last_progress, played;
    uint64_t starved; /* Clock time since when the app has sent nothing, or 0. */
    unsigned kind, volume;
    int      failed;
};
int r1_audio_step(struct r1_audio_service *);
int r1_audio_end(struct r1_audio_service *);
