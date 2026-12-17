#ifndef MARATHON_SOC1_STARTUP_H
#define MARATHON_SOC1_STARTUP_H
#include "axi.h"
struct soc1_startup {
    struct soc1_axi *bus;
    struct soc1_hif *hif;
    volatile const uint32_t *wifi;
    size_t bytes;
    int attempted,ready,channel_active;
};
/* The exclusive owner has already admitted the region and calibration
 * policy, installed EMI and enabled the prepared queues. A failed start
 * freezes this lease until hardware recovery. Deadline is monotonic us. */
int soc1_boot_n9(struct soc1_startup *,const struct gen4m_region [3],int,uint64_t);
#endif
