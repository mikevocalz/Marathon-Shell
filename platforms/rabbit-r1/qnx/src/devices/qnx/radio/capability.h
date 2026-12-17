#ifndef MARATHON_SOC1_CAPABILITY_H
#define MARATHON_SOC1_CAPABILITY_H
#include "startup.h"
struct soc1_caps {
    uint16_t chip,firmware,build;
    uint8_t mac[6],ht,vht,band5,bw,streams;
};
int soc1_parse_caps(const uint8_t *,size_t,uint8_t,struct soc1_caps *);
int soc1_query_caps(struct soc1_startup *,struct soc1_caps *,uint64_t);
#endif
