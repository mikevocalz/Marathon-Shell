#ifndef R1_MSDC_H
#define R1_MSDC_H
#include "media.h"

/* Exclusive access to an inherited, idle MSDC0 only. No card initialization. */
struct r1_bus {
    void *ctx;
    uint32_t (*get)(void *, unsigned reg);
    void (*put)(void *, unsigned reg, uint32_t value);
    uint64_t (*us)(void *);
};
enum r1_result {
    R1_OK,
    R1_NO_HOST,
    R1_BUSY,
    R1_CLOCK,
    R1_TIMEOUT,
    R1_TRANSFER,
    R1_RESPONSE,
    R1_FIFO,
    R1_CARD,
    R1_LAYOUT
};
struct r1_report {
    enum r1_result         result;
    enum r1_scan           scan;
    uint32_t               sectors, reads;
    struct r1_boot_record  record;
    struct r1_header_error header;
    struct r1_counters     counters;
};
struct r1_calibration;
#ifdef R1_NVDATA_READ
int r1_msdc_factory_wifi(const struct r1_bus *, struct r1_calibration *);
/* The same read, then the Bluetooth address. The address is optional: if it
 * cannot be read it is zero and the result still stands. */
int r1_msdc_factory_radio(const struct r1_bus *, struct r1_calibration *, uint8_t address[6]);
#endif
void r1_probe_msdc(const struct r1_bus *, struct r1_report *);
#endif
