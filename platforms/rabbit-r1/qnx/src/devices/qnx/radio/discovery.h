#pragma once
#include "firmware-set.h"
#include "scan-service.h"

/* The board supplies the active single-SKU domain and its permitted
 * frequencies. This driver only narrows that list for passive discovery. */
struct soc1_policy {
    uint8_t country[2];
    struct soc1_channels channels;
    uint32_t flags[64];
};
int soc1_policy_valid(const struct soc1_policy *);
struct soc1_discovery {
    struct soc1_startup radio;
    struct soc1_hif hif;
    struct scan_worker scanner;
    int attempted;
};
/* One use per hardware reset. The board owns the clocks, BTIF setup,
 * protected mappings and interrupt policy. The authorize callback confirms
 * exclusive polling access after ring binding and scheduler readback.
 * It must leave DMA disabled and all CPU interrupts masked.
 * Keep the session, bus, firmware and mappings pinned through worker exit. */
int soc1_start_discovery(struct soc1_discovery *,struct soc1_axi *,
                         volatile uint32_t *,size_t,const struct soc1_image *,
                         const struct soc1_policy *,int (*authorize)(void *,uint64_t),
                         int (*wait_us)(void *,unsigned),uint64_t deadline);
