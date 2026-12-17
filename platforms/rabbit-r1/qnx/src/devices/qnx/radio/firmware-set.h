#pragma once
#include "domain.h"
#include "gen4m.h"
#include "calibration.h"
/* Immutable source buffers from the signed filesystem stay pinned until
 * the BTIF and N9 downloads are acknowledged. Staging memory is private. */
struct soc1_image {
    struct r1_patch patches[4];
    struct gen4m_region n9[3];
    struct firmware_blob classic;
    struct r1_calibration calibration;
};
int soc1_stage_verified(struct soc1_image *,const struct firmware_blob [5],
                        const uint8_t *,size_t,uint8_t *,size_t);
