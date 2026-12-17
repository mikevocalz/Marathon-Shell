#pragma once
#include "btif.h"
#include "discovery.h"
struct r1_bus;

/* The BSP must retain the exclusive clock, power, interrupt and memory
 * grants until the worker is joined and the device quiesced. The two
 * memory pools are disjoint, pinned, uncached normal memory. All callbacks
 * use monotonic microseconds. The BTIF port must reject lost ownership. */
struct soc1_board {
    struct firmware_blob wmt_config;
    struct soc1_domain domain;
    struct soc1_axi dma;
    struct btif_port btif;
    struct soc1_discovery session;
    volatile uint32_t *wifi;
    size_t aperture;
    uint8_t *shared;
    size_t shared_size;
    uint64_t shared_phys;
    int (*release_to_btif)(void *,uint64_t);
    int (*admit_wlan)(void *,uint64_t);
    int (*authorize_dma)(void *,uint64_t);
    int attempted;
};
/* Read calibration from the inherited idle eMMC controller. Firmware must
 * remain immutable throughout. Success permits r1_run_scan on session.scanner.
 * A failed hardware attempt requires teardown by the owner before retry. */
int soc1_board_start(struct soc1_board *,const void *,size_t,const struct r1_bus *,
                     const struct firmware_blob [5],const struct soc1_policy *,uint64_t);
/* Production entry point for the fixed firmware set in the signed IFS. */
int soc1_board_load(struct soc1_board *,const void *,size_t,const struct r1_bus *,
                    const struct soc1_policy *,uint64_t);
