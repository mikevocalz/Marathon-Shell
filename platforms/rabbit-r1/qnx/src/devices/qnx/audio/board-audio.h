#pragma once
#include "service.h"
#include "amp-bus.h"

/* One worker in the same process as the WACS2 owner. Board startup grants
 * the clocks, powered I2C0, pad mux and exclusive, noncached SRAM mapping.
 * Channel publication is allowed only after validating the remaining leases. */
struct r1_audio_board {
    void *ctx;
    int (*exclusive)(void *);
    struct amp_bus amp_bus;
    volatile uint32_t *afe,*top,*infra,*gpio;
    int16_t *sram;
    struct r1_amp amp;
    struct sound io;
    struct r1_audio_service output;
    uint64_t progress;
    int recording,retired;
};
int r1_audio_bind(struct r1_audio_board *,const void *,size_t,struct audio_endpoint *);
int r1_input_start(struct r1_audio_board *,int consent);
int r1_input_read(struct r1_audio_board *,int16_t *,unsigned frames);
int r1_input_stop(struct r1_audio_board *);
