#pragma once
#include "resources.h"
struct soc1_board;
/* Embed first in the BSP owner. exclusive covers SPM, RGU and infracfg,
 * independently of firmware/driver ownership of the WLAN data path. */
struct soc1_io {
    struct soc1_board *board;
    int (*exclusive)(void *);
    volatile uint32_t *bank[3];
    struct soc1_resources pools;
    int active;
    enum { BTIF_IDLE, BTIF_INHERITED, BTIF_PENDING, BTIF_ENABLED } clock;
};
int soc1_io_configure(struct soc1_io *,struct soc1_board *,int (*)(void *));
int soc1_io_open(struct soc1_io *,const void *,size_t);
int soc1_io_close(struct soc1_io *);
/* Call with MCU reset asserted before PIO bind and after PIO drain. */
int soc1_btif_clock(struct soc1_io *,int enable,uint64_t deadline);
int soc1_io_validate(const void *,size_t,struct soc1_resources *);
