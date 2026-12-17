#ifndef MARATHON_SOC1_DOWNLOAD_H
#define MARATHON_SOC1_DOWNLOAD_H
#include "gen4m.h"
/* HIF must own both queues. submit completes before buffer reuse.
 * result strips RXD, returning only the INIT_WIFI_EVENT and result. */
struct soc1_hif {
    void *ctx;
    int (*submit)(void *, int data_queue, const uint8_t *, size_t, uint64_t deadline);
    int (*result)(void *, uint8_t *, size_t, uint64_t deadline);
    uint64_t (*now)(void *);
    uint8_t sequence;
};
int soc1_download(struct soc1_hif *, const struct gen4m_region [3], uint64_t);
/* Issue only after successful N9 transfer and board calibration admission. */
int soc1_start_n9(struct soc1_hif *,int delay_calibration,uint64_t deadline);
#endif
