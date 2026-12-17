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
/* The E1 co-clock board requires these settings after the ROM patches.
 * The owner releases MCU reset, retaining the register/EMI lease through
 * the subsequent ready poll. These routines never change reset or rails. */
int soc1_domain_commit_rom(struct soc1_domain *);
int soc1_domain_wait_mcu(struct soc1_domain *,uint64_t (*)(void *),uint64_t);
