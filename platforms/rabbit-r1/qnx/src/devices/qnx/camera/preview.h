#ifndef R1_PREVIEW_H
#define R1_PREVIEW_H
#include <stddef.h>
#include <stdint.h>

/* One completed, CPU-owned HI846 preview frame from MT6765 CAMSV. No
 * ownership transfer. Destination is 480 x 360 QNX Screen RGBA8888.
 * The source DMA region and destination must not overlap. */
enum { R1_PITCH = 2040, R1_LINES = 1224, R1_WIDTH = 480, R1_HEIGHT = 360 };
#ifdef __cplusplus
extern "C"
#endif
int r1_preview(const uint8_t *raw, size_t bytes, size_t pitch, uint32_t *rgba,
               size_t pixels);
#endif
