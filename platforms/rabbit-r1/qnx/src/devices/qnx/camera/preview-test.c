#include "preview.h"
#include <assert.h>
#include <string.h>
static uint8_t raw[R1_LINES][R1_PITCH + 4];
static uint32_t out[R1_HEIGHT * R1_WIDTH + 1];
int main(void) {
  size_t count = R1_HEIGHT * R1_WIDTH;
  const uint8_t *p = raw[0];
  out[count] = 123;
  assert(!r1_preview(p, sizeof raw - 1, sizeof raw[0], out, count));
  assert(!r1_preview(p, sizeof raw, R1_PITCH - 1, out, count));
  assert(!r1_preview(p, sizeof raw, SIZE_MAX, out, count));
  assert(!r1_preview(p, sizeof raw, sizeof raw[0], out, count - 1));
  assert(!r1_preview(NULL, sizeof raw, sizeof raw[0], out, count));
  /* Two red cells per group of four pixels. Padding is white. */
  for (int y = 0; y < R1_LINES; ++y) {
    memset(raw[y] + R1_PITCH, 255, 4);
    if (y % 2) {
      const uint8_t red[] = {255, 3, 240, 63, 0};
      for (int x = 0; x < R1_PITCH; x += 5)
        memcpy(raw[y] + x, red, 5);
    }
  }
  assert(r1_preview(p, sizeof raw, sizeof raw[0], out, count));
  for (size_t i = 0; i < count; ++i) assert(out[i] == 0xff0000ffu);
  memset(raw, 0xff, sizeof raw);
  assert(r1_preview(p, sizeof raw, R1_PITCH, out, count));
  assert(out[0] == 0xffffffffu && out[count - 1] == 0xffffffffu && out[count] == 123);
}
