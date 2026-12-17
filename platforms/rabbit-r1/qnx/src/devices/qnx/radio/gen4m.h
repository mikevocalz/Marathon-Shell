#ifndef MARATHON_GEN4M_H
#define MARATHON_GEN4M_H
#include "stage.h"
struct gen4m_region {
    uint32_t address, length, mode;
    const uint8_t *source;
};
/* Caller verifies the complete stock SHA-256 manifest before parsing.
 * Stage into private RAM, never directly into hardware. Returned source
 * pointers borrow the file until the chip has acknowledged all transfers. */
int gen4m_prepare(struct firmware_blob, uint8_t *, size_t, struct gen4m_region [3]);
#endif
