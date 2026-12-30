#pragma once
#include "audio/board-audio.h"
#include "camera/publisher.h"
#include "radio/scan-service.h"
/* One joinable worker per admitted device. The board owner pins its grant
 * through join. A negative result requires inspection before releasing it. */
struct r1_worker_control {
    uint32_t stop;
};
static inline void r1_worker_stop(struct r1_worker_control *c) {
    __atomic_store_n(&c->stop, 1, __ATOMIC_RELEASE);
}
int r1_run_camera(struct r1_worker_control *, struct camera_worker *);
int r1_run_scan(struct r1_worker_control *, struct scan_worker *);
int r1_run_audio(struct r1_worker_control *, struct r1_audio_board *, const void *, size_t);

#ifdef R1_NVDATA_READ
#include "radio/board-radio.h"
#ifdef __QNXNTO__
#include "radio/qnx-memory.h"
/* Caller owns m. Stop, join, quiesce and assert reset before soc1_memory_close, then soc1_io_close. */
int r1_run_mapped_wifi(struct r1_worker_control *, struct soc1_board *, struct soc1_memory *,
                       const struct r1_bus *, const struct soc1_policy *, uint64_t);
#endif
int r1_run_wifi(struct r1_worker_control *, struct soc1_board *, const void *, size_t,
                const struct r1_bus *, const struct soc1_policy *, uint64_t);

/* Bluetooth, on its own thread. The Wi-Fi worker makes the controller
 * available with r1_radio_ready, then never touches the control link again.
 * Serves H4 on the socket at path until stopped. Stop and join this worker
 * before the Wi-Fi worker is torn down or the controller is reset. */
#include "radio/bt-socket.h"
int r1_radio_ready(const struct soc1_board *);
int r1_run_bluetooth(struct r1_worker_control *, struct soc1_board *, const char *path);
#endif
