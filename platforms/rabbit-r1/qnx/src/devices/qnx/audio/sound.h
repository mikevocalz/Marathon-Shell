#pragma once
#include <stdint.h>
/* The board owner supplies exclusive powered routes, masked PMIC access and
 * the factory AW87xxx Music/Off profiles on I2C0 address 0x58. */
struct sound {
    void *ctx;
    int (*owned)(void *);
    int (*pmic)(void *,unsigned reg,unsigned mask,unsigned value);
    int (*amp)(void *,int music);
    int (*afe)(void *,unsigned reg,uint32_t *value,int write);
};
struct pcm {
    uint32_t base,bytes,last;
    unsigned rate,frame,settle;
    int capture;
};
int r1_speaker(struct sound *,unsigned percent);
int r1_mics(struct sound *,unsigned main_db,unsigned secondary_db);
int r1_pcm_prepare(struct sound *,struct pcm *,uint32_t base,uint32_t bytes,
                   unsigned rate,int capture);
int r1_pcm_progress(struct sound *,struct pcm *,unsigned *frames);
void r1_pcm_settle(struct pcm *,int16_t *,unsigned frames);

/* Bind a prepared, stopped ring before enabling DMA. The owner must keep the
 * noncached mapping pinned until DMA stops. Single service thread per ring. */
struct r1_stream {
    struct pcm ring;
    unsigned char *mapped;
    uint64_t last_us;
};
int r1_stream_bind(struct sound *,struct r1_stream *,const struct pcm *,
                   void *mapping,unsigned mapped_bytes,uint64_t now_us);
/* Playback supplies up to capacity frames, with silence for the remainder.
 * Capture requires space for all completed frames. Return transferred frames,
 * or -1 if the owner must stop DMA and reprepare the ring. */
int r1_stream_pump(struct sound *,struct r1_stream *,int16_t *samples,
                   unsigned capacity,uint64_t now_us);
