#include "preview.h"

/* CAMSV packs the low bit first in a continuous stream, unlike CSI-2. */
static unsigned cell(const uint8_t *p, unsigned shift) {
  return (p[0] | (p[1] << 8) | (p[2] << 16)) >> shift;
}
static unsigned level(unsigned v) {
  return v <= 64 ? 0 : ((v - 64) * 255 + 479) / 959;
}
int r1_preview(const uint8_t *raw, size_t bytes, size_t pitch, uint32_t *rgba,
               size_t pixels) {
  if (!raw || !rgba || pitch < R1_PITCH || pitch % 4 ||
      bytes / pitch < R1_LINES || pixels < R1_WIDTH * R1_HEIGHT)
    return 0;
  /* Center-sample one complete Gb/B/R/Gr cell per output pixel. This
   * linear diagnostic view intentionally omits vendor ISP color tuning. */
  /* For an even Bayer pair the first bit is at offset 0 or 4.
   * Each pair fits in exactly three readable bytes, even at the edge. */
  uint16_t offsets[R1_WIDTH];
  for (unsigned x = 0; x < R1_WIDTH; ++x)
    offsets[x] = ((2 * x + 1) * 816 / (2 * R1_WIDTH)) * 20;
  uint8_t levels[1024];
  for (unsigned i = 0; i < 1024; ++i) levels[i] = level(i);
  for (unsigned y = 0; y < R1_HEIGHT; ++y) {
    unsigned row = ((2 * y + 1) * 612 / (2 * R1_HEIGHT)) * 2;
    const uint8_t *top = raw + row * pitch, *bottom = top + pitch;
    for (unsigned x = 0; x < R1_WIDTH; ++x) {
      unsigned offset = offsets[x] >> 3, shift = offsets[x] & 7;
      unsigned a = cell(top+offset,shift), b = cell(bottom+offset,shift);
      unsigned green = ((a & 1023) + ((b >> 10) & 1023) + 1) >> 1;
      *rgba++ = 0xff000000u | levels[b & 1023] | (levels[green] << 8) |
                (levels[(a >> 10) & 1023] << 16);
    }
  }
  return 1;
}
