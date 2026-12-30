#ifndef R1_MEDIA_H
#define R1_MEDIA_H
#include "../startup/boot_record.h"

struct r1_media {
    void    *context;
    uint32_t sectors;
    int (*read)(void *context, uint32_t lba, uint8_t data[512]);
};

enum r1_scan {
    R1_SCAN_OK,
    R1_IO,
    R1_GEOMETRY,
    R1_HEADER,
    R1_TABLE,
    R1_PARTITIONS,
    R1_RECORD,
    R1_NO_DISK_ID
};

/* Only successful scans publish the record. No write operation exists. */
struct r1_header_error {
    char        copy; /* P primary, B backup, M mirrored fields */
    const char *reason;
    uint32_t    entries;
};
enum r1_scan r1_scan_media(const struct r1_media *, struct r1_boot_record *);
enum r1_scan r1_scan_media_detail(const struct r1_media *, struct r1_boot_record *,
                                  struct r1_header_error *);
/* Diagnostic counters only, never publish a usable record for a blank ID. */
struct r1_counters {
    unsigned tries[2], successful[2];
};
#if defined(R1_OBSERVE_BLANK_ID) && R1_OBSERVE_BLANK_ID
enum r1_scan r1_observe_media(const struct r1_media *, struct r1_boot_record *,
                              struct r1_header_error *, struct r1_counters *);
#endif
#ifdef R1_NVDATA_READ
struct r1_calibration;
int r1_read_factory_wifi(const struct r1_media *, struct r1_calibration *);
int r1_read_factory_bluetooth(const struct r1_media *, uint8_t[6]);
#endif
char r1_boot_suffix(const char *args, size_t bytes);
#endif
