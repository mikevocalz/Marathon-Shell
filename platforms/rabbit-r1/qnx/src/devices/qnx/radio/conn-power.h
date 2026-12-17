#pragma once
#include "domain.h"
enum soc1_power_state { SOC1_COLD, SOC1_TRANSITION, SOC1_POWERED, SOC1_STOPPED };
struct soc1_power {
    enum soc1_power_state state;
    struct soc1_domain *domain;
    uint64_t (*now)(void *);
    int (*rails)(int);
    struct soc1_resources pools;
};
/* Requires exclusive SPM/infra access, internal VCN33 and asserted MCU
 * reset. On an ambiguous write leave all grants pinned for recovery. */
int soc1_power_on(struct soc1_power *,const void *,size_t,uint64_t);
/* Only after stopping DMA, joining workers and asserting MCU reset. */
int soc1_power_off(struct soc1_power *,uint64_t);
