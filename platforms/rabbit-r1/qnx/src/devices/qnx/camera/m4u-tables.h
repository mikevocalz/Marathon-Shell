#ifndef MARATHON_M4U_TABLES_H
#define MARATHON_M4U_TABLES_H
#include "capture.h"
/* Private, detached translation tables. Never replace the shared MMU
 * root while display, codecs, or any other master may still own it. */
enum { R1_L2_COUNT=(R1_CAM_DMA+1048575)/1048576 };
struct camera_tables {
    uint32_t directory[4096];
    uint32_t pages[R1_L2_COUNT][256];
};
int camera_prepare_tables(struct camera_tables *, uint64_t table_pa,
                          uint64_t buffer_pa, uint32_t iova, int mode4g);
#endif
