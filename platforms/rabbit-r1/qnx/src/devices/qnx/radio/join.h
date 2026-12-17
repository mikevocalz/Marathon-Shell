#pragma once
#include "scan.h"

/* The station owner grants one calibrated channel after installing the
 * BSS and peer in firmware. Passive scan permission is insufficient. */
struct soc1_join {
    struct soc1_station station;
    struct soc1_ap ap;
    uint16_t aid,status;
    unsigned phase;
    uint8_t request[384];
    size_t bytes;
    uint64_t deadline;
};
enum { JOIN_IDLE, JOIN_AUTH, JOIN_ASSOC, JOIN_EAPOL, JOIN_FAILED };
int soc1_join_begin(struct soc1_join *,const struct soc1_station *,
                    const struct soc1_frame *,uint8_t,const uint8_t *,size_t,uint64_t);
/* Return 1 for the next request, 2 for association, 0 for unrelated
 * traffic and -1 for rejection. The supplicant owns port authorization. */
int soc1_join_reply(struct soc1_join *,const uint8_t *,size_t,uint8_t,uint64_t);
int soc1_join_send(struct soc1_axi *,struct soc1_join *,
                   int (*channel_granted)(void *,unsigned,const uint8_t *));
/* Pump one RX0 record. Submit the association request only after the
 * target AP accepts authentication and the channel grant is renewed. */
int soc1_join_poll(struct soc1_axi *,struct soc1_join *,
                   int (*channel_granted)(void *,unsigned,const uint8_t *));
/* One turn on a nonblocking packet descriptor. The station worker owns
 * the descriptor and the granted channel through this call. */
int soc1_join_eapol(struct soc1_axi *,const struct soc1_join *,int fd,uint64_t until);
