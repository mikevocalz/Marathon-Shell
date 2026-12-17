#include "stage.h"
#include <string.h>
int prepare_soc1(const struct firmware_blob input[4], uint8_t *ram, size_t bytes,
                 struct r1_patch records[4]) {
    if (!input || !ram || !records || bytes != 0x400000) return -1;
    struct r1_patch next[4];
    size_t offsets[3], end = 0;
    for (unsigned i=0; i<4; ++i) {
        if (r1_wmt_patch(i, input[i].bytes, input[i].size, next+i)) return -1;
        if (i == 3) break; /* The classic patch uses BTIF, never shared RAM. */
        const uint8_t *p = next[i].address;
        size_t start = p[0] | (p[1]<<8) | (p[2]<<16);
        if (input[i].size <= 48 || start < end || start >= bytes ||
            input[i].size-48 >= bytes-start) return -1;
        offsets[i] = start;
        end = start + input[i].size-48;
    }
    /* Commit only after checking every file, including the final patch. */
    memset(ram, 0, bytes);
    for (unsigned i=0; i<3; ++i)
        memcpy(ram+offsets[i],input[i].bytes+48,input[i].size-48);
    memcpy(records,next,sizeof next);
    return 0;
}
