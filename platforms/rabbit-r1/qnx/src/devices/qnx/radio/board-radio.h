#pragma once
#include "btif.h"
#include "conn-power.h"
#include "discovery.h"
#include "conn-link.h"
struct r1_bus;

/* The BSP must retain the exclusive RGU, clock, power, interrupt and memory
 * grants until the worker is joined and the device quiesced. The two
 * memory pools are disjoint, pinned, uncached normal memory. All callbacks
 * use monotonic microseconds. The BTIF port must reject lost ownership. */
struct soc1_board {
    struct soc1_io       *io;
    struct firmware_blob  wmt_config;
    struct soc1_domain    domain;
    struct soc1_axi       dma;
    struct btif_port      btif;
    struct soc1_discovery session;
    volatile uint32_t    *wifi;
    size_t                aperture;
    uint8_t              *shared;
    size_t                shared_size;
    uint64_t              shared_phys;
    int (*admit_wlan)(void *, uint64_t);
    int (*authorize_dma)(void *, uint64_t);
    /* The mapped QNX path owns a cold power cycle. Other BSPs may
     * supply a pre-powered controller and an already bound PIO port. */
    struct soc1_power power;
    void             *cold_btif;
    /* The control link, up before Wi-Fi starts. After a successful start
     * the Bluetooth worker is its only user. */
    struct soc1_conn conn;
    int              bluetooth_allowed;    /* Set once by r1_run_wifi, read with r1_radio_ready. */
    uint8_t          bluetooth_address[6]; /* Factory record. Zero if unreadable. */
    int              attempted;
};
/* Read calibration from the inherited idle eMMC controller. Firmware must
 * remain immutable throughout. Success permits r1_run_scan on session.scanner.
 * A failed hardware attempt requires teardown by the owner before retry. */
int soc1_board_start(struct soc1_board *, const void *, size_t, const struct r1_bus *,
                     const struct firmware_blob[5], const struct soc1_policy *, uint64_t);
/* Production entry point for the fixed firmware set in the signed IFS. */
int soc1_board_load(struct soc1_board *, const void *, size_t, const struct r1_bus *,
                    const struct soc1_policy *, uint64_t);
