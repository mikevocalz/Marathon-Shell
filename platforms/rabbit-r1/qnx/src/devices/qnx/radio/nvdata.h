#ifndef MARATHON_NVDATA_H
#define MARATHON_NVDATA_H
#include "calibration.h"
#include "../../../../physical/storage/media.h"
/* Only a bounded read of APCFG/APRDEB/WIFI. The owner has verified both
 * GPT copies and supplies the nvdata partition, in 512-byte sectors. */
int soc1_nvdata(const struct r1_media *,uint32_t,uint32_t,struct r1_calibration *);
#endif
