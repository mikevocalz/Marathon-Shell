#ifndef MARATHON_CAMERA_CHANNEL_H
#define MARATHON_CAMERA_CHANNEL_H
#include <stdint.h>
#include <string.h>
#include "preview.h"
#ifdef R1_WORKER_TEST
#define CAMERA_NODE "/marathon-test-cam"
#else
#define CAMERA_NODE "/marathon-hi846-v4"
#endif
#define CAMERA_MAGIC 0x4D434104u
enum { CAMERA_IDLE, CAMERA_REQUEST, CAMERA_CAPTURE, CAMERA_READY, CAMERA_FAILED, CAMERA_STOP, CAMERA_ABANDONED,
       CAMERA_RESERVING, CAMERA_READING };
struct camera_channel {
  uint32_t magic, state, generation, result, front;
  uint32_t pixels[R1_HEIGHT*R1_WIDTH];
};
static inline unsigned camera_get(const uint32_t *v) {return __atomic_load_n(v,__ATOMIC_ACQUIRE);}
static inline void camera_put(uint32_t *v, unsigned n) {__atomic_store_n(v,n,__ATOMIC_RELEASE);}
static inline int camera_claim(uint32_t *v, unsigned was, unsigned next) {
  return __atomic_compare_exchange_n(v,&was,next,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
/* Never publish IDLE while the previous image is still in shared memory.
 * A worker retiring the mapping may set STOP at any time. */
static inline int camera_release_frame(struct camera_channel *c) {
    memset(c->pixels,0,sizeof c->pixels);
    return camera_claim(&c->state,CAMERA_READING,CAMERA_IDLE);
}
/* Call on the sole producer thread after capture returns. A reader which
 * already won the frame owns its pixels until camera_release_frame. */
static inline void camera_stop_worker(struct camera_channel *c) {
    unsigned previous=__atomic_exchange_n(&c->state,CAMERA_STOP,__ATOMIC_ACQ_REL);
    camera_put(&c->magic,0);
    if(previous!=CAMERA_READING) memset(c->pixels,0,sizeof c->pixels);
}
/* The worker retains its DMA lease until capture completes. A timed-out
 * client may drop a completed result but never recycle an active buffer. */
static inline void camera_abandon(struct camera_channel *c) {
    for (;;) {
        unsigned state=camera_get(&c->state);
        if (state==CAMERA_REQUEST || state==CAMERA_CAPTURE) {
            if (camera_claim(&c->state,state,state==CAMERA_CAPTURE?CAMERA_ABANDONED:CAMERA_IDLE)) return;
        } else if (state==CAMERA_READY || state==CAMERA_FAILED) {
            if (camera_claim(&c->state,state,CAMERA_READING)) {
                camera_release_frame(c);
                return;
            }
        } else return;
    }
}
#endif
