#ifndef MARATHON_SOC1_AXI_H
#define MARATHON_SOC1_AXI_H
#include "download.h"
/* The board owner supplies exclusive, uncached mappings of the resolved
 * Wi-Fi DMA pool and the CONNAC WPDMA bank. prepare requires an idle controller. Bind only reset queues.
 * The polling path requires explicit admission and masked interrupts. */
struct soc1_axi {
    uint8_t *pool;
    size_t bytes;
    uint32_t physical;
    volatile uint32_t *pdma;
    size_t register_bytes;
    void *context;
    uint64_t (*now)(void *);
    int (*owned)(void *);
    unsigned tx,rx,cmd,raw;
    int prepared,poisoned,bound;
    volatile const uint32_t *lpctl;
};
static inline int soc1_axi_owned(const struct soc1_axi *a) {
    return a && a->owned && a->owned(a->context)==1 &&
           (!a->lpctl || !(*a->lpctl&1u));
}
int soc1_axi_valid(const struct soc1_axi *);
int soc1_axi_start_polling(struct soc1_axi *,uint64_t);
int soc1_axi_prepare(struct soc1_axi *,struct soc1_hif *);
int soc1_axi_bind(struct soc1_axi *);
/* TX15 handles operational commands. RX1 returns a complete RXD + event. */
int soc1_axi_command(struct soc1_axi *,const uint8_t *,size_t,uint64_t);
int soc1_axi_event(struct soc1_axi *,uint8_t *,size_t,uint64_t);
int soc1_event_pending(struct soc1_axi *);
/* Nonblocking RX0. Zero means no completed frame. */
int soc1_axi_receive(struct soc1_axi *,uint8_t *,size_t);
#endif
