#pragma once
#include "axi.h"
#include <sys/socket.h>
#include <net/if.h>
struct soc1_tap {
    int fd,control;
    unsigned index;
    char name[IFNAMSIZ];
    uint8_t local[6],queued[1518];
    size_t length;
};
/* Create the link-layer endpoint for the supplicant. This does not grant
 * data transfer or start DHCP. */
int soc1_tap_prepare(struct soc1_tap *,const uint8_t [6]);
int soc1_tap_open(struct soc1_tap *,const struct soc1_station *);
int soc1_tap_close(struct soc1_tap *);
/* One RX0 record and one queued stack packet per scheduling turn.
 * The owner closes TAP on link loss and reopens only after authorization. */
int soc1_tap_step(struct soc1_tap *,struct soc1_axi *,const struct soc1_station *,
                  int (*eapol)(void *,const uint8_t *,size_t),void *);
