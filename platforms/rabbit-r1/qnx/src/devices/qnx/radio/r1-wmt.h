#ifndef R1_WMT_H
#define R1_WMT_H
#include <stdint.h>
#include <stddef.h>
struct r1_patch { uint32_t number; uint8_t address[4]; char name[256]; };
/* MT6765 SOC1 E1 board firmware. Caller authenticates files against the
 * stock image manifest before preparing records. No MMIO or radio power. */
int r1_wmt_patch(unsigned index, const uint8_t *file, size_t bytes, struct r1_patch *out);
#endif
