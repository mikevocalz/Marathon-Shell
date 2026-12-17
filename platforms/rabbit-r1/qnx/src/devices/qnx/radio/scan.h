#pragma once
#include "startup.h"
struct soc1_ap {uint8_t mac[6],ssid[32],length,channel,privacy,rsn,rcpi;};
int soc1_beacon(const uint8_t *,size_t,uint8_t,struct soc1_ap *);
int soc1_passive(struct soc1_startup *,uint8_t,uint16_t,uint64_t);
struct soc1_networks {unsigned count; struct soc1_ap ap[32];};
int soc1_collect(struct soc1_axi *,uint16_t,struct soc1_networks *);

/* Scan-only lease. Return a complete list atomically or leave it unchanged. */
int soc1_discover(struct soc1_startup *,uint8_t,uint16_t,uint64_t,
                  struct soc1_networks *,int (*wait_us)(void *,unsigned));

/* Board supplies the intersection of current region and calibrated channels.
 * Passing hardware capability alone must never extend this list. */
struct soc1_channels {uint8_t count,band5,channel[64];};
/* The map must be zero initialized. Discard it on failure. */
int soc1_validate_channels(const struct soc1_channels *,uint8_t [256]);
int soc1_discover_channels(struct soc1_startup *,uint8_t,const struct soc1_channels *,
                           uint64_t,struct soc1_networks *,int (*)(void *,unsigned));
