#include "preview.h"
#include <assert.h>
#include <string.h>
static uint8_t raw[R1_LINES][R1_PITCH + 4];
static uint32_t out[R1_HEIGHT * R1_WIDTH + 1];
static void paired(unsigned first,unsigned second) {
  for(unsigned row=0;row<R1_LINES;row++) {
    for(unsigned x=0;x<R1_PITCH;x+=5) {
      uint64_t bits=first|((uint64_t)first<<10)|((uint64_t)second<<20)|((uint64_t)second<<30);
      for(unsigned i=0;i<5;i++) raw[row][x+i]=(uint8_t)(bits>>(8*i));
    }
  }
}
int main(void) {
  size_t count = R1_HEIGHT * R1_WIDTH;
  const uint8_t *p = raw[0];
  out[count] = 123;
  assert(!r1_preview(p, sizeof raw - 1, sizeof raw[0], out, count));
  assert(!r1_preview(p, sizeof raw, R1_PITCH - 1, out, count));
  assert(!r1_preview(p, sizeof raw, SIZE_MAX, out, count));
  assert(!r1_preview(p, sizeof raw, sizeof raw[0], out, count - 1));
  assert(!r1_preview(NULL, sizeof raw, sizeof raw[0], out, count));
  assert(!r1_preview(p,sizeof raw,sizeof raw[0],(uint32_t *)(void *)raw,count));
  paired(64,64);
  assert(r1_preview(p,sizeof raw,sizeof raw[0],out,count) && out[0]==0xff000000u);
  /* The same near-black RAW10 code is not the same linear signal at
   * all four sites. Both green sites contribute before quantization. */
  paired(69,69);
  assert(r1_preview(p,sizeof raw,sizeof raw[0],out,count));
  assert(out[0]==0xff120f0fu && out[count-1]==0xff120f0fu);
  paired(544,544);
  assert(r1_preview(p,sizeof raw,sizeof raw[0],out,count) && out[0]==0xffbcbcbcu);
  paired(1023,64);
  assert(r1_preview(p,sizeof raw,sizeof raw[0],out,count));
  /* 10/17 white on the left, 7/17 white on the right. */
  assert(out[0]==0xffcacacau && out[count-1]==0xffacacacu);
  memset(raw,0,sizeof raw);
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
