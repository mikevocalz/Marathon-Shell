#include "calibration.h"
#include <string.h>

int r1_calibration_copy(struct r1_calibration *out, const uint8_t *src, size_t n) {
    /* Rabbit CFG_Wifi_File.h, part 1. Accept only the observed R1 layout.
     * The two 5 GHz capability fields are separate from channel permission. */
    if (!out || !src || n!=sizeof out->bytes || src[0]!=1 || src[1]!=8 ||
        src[197]>1 || src[240]>1 || (src[240] && !src[197])) return -1;
    struct r1_calibration copy={0};
    memcpy(copy.bytes,src,4);
    memcpy(copy.bytes+12,src+12,n-12);
    *out=copy;
    return 0;
}
