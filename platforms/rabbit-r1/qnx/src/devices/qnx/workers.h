#pragma once
#include "audio/board-audio.h"
#include "camera/publisher.h"
#include "radio/scan-service.h"
/* One joinable worker per admitted device. The board owner pins its grant
 * through join. A negative result requires inspection before releasing it. */
struct r1_worker_control {uint32_t stop;};
static inline void r1_worker_stop(struct r1_worker_control *c){
    __atomic_store_n(&c->stop,1,__ATOMIC_RELEASE);
}
int r1_run_camera(struct r1_worker_control *,struct camera_worker *);
int r1_run_scan(struct r1_worker_control *,struct scan_worker *);
int r1_run_audio(struct r1_worker_control *,struct r1_audio_board *,const void *,size_t);

#ifdef R1_NVDATA_READ
#include "radio/board-radio.h"
#ifdef __QNXNTO__
#include "radio/qnx-memory.h"
/* Caller owns m. Stop, join, quiesce and assert reset before soc1_memory_close, then soc1_io_close. */
int r1_run_mapped_wifi(struct r1_worker_control *,struct soc1_board *,struct soc1_memory *,
                       const struct r1_bus *,const struct soc1_policy *,uint64_t);
#endif
int r1_run_wifi(struct r1_worker_control *,struct soc1_board *,const void *,size_t,
                const struct r1_bus *,const struct soc1_policy *,uint64_t);
#endif
