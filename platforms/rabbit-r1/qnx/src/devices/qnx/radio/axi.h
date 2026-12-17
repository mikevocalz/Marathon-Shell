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
    /* Optional station mode. Set before prepare, keep through teardown. */
    struct soc1_tx_queue *data;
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
/* Owner serializes TX, RX and link changes on the same worker. */
struct soc1_tx_queue {
    unsigned next, pending;
    uint8_t busy[256],peer[256];
};
enum soc1_port { SOC1_CLOSED, SOC1_AUTHENTICATING, SOC1_OPEN, SOC1_CCMP };
struct soc1_station {
    enum soc1_port port;
    uint8_t local[6], wlan, own_mac, queue;
};
int soc1_tx_management(struct soc1_axi *,const struct soc1_station *,const uint8_t *,size_t,uint64_t);
/* Serialized worker only. Check before dequeuing a supplicant packet. */
int soc1_tx_available(struct soc1_axi *);
/* Submit a single Ethernet II frame. 1 queued, 0 backpressure, -1 rejected. */
int soc1_tx_frame(struct soc1_axi *,const struct soc1_station *,const uint8_t *,size_t);
/* RX0 delivers translated frames and token reports. The caller must pass
 * EAPOL to the supplicant separately. No packet pointer survives the call. */
enum soc1_rx_result { SOC1_RX_ERROR=-1, SOC1_RX_EMPTY, SOC1_RX_DROP,
                      SOC1_RX_COMPLETE, SOC1_RX_EAPOL, SOC1_RX_ETHERNET };
int soc1_rx_frame(struct soc1_axi *,const struct soc1_station *,uint8_t *,size_t,size_t *);
int soc1_tx_report(struct soc1_axi *,const uint8_t *,size_t);
#endif
