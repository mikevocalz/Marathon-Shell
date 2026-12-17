#pragma once
#include "resources.h"
/* Board owner retains power, reset, EMI protection, clock votes and mapped
 * banks. Each callback must fail on loss of its lease. No implicit reset. */
struct soc1_domain {
    void *ctx;
    int (*held_in_reset)(void *);
    int (*protected_pool)(void *,uint64_t,size_t);
    int (*read32)(void *,uint32_t,uint32_t *);
    int (*write32)(void *,uint32_t,uint32_t);
    int (*delay_us)(void *,unsigned);
    int ready,retired;
    struct soc1_resources resources;
};
int soc1_domain_prepare(struct soc1_domain *,const void *,size_t);
/* Commit the E1 co-clock settings after publishing ROM patches, release
 * CONNSYS reset, then wait for MCU ready. Requires exclusive access to
 * RGU across the entire call, including after reset deassertion. */
int soc1_domain_start_mcu(struct soc1_domain *,uint64_t (*)(void *),uint64_t);
