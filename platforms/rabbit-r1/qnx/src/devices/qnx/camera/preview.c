#include "preview.h"
#include <math.h>

/* A Gb/B and R/Gr pair occupies twenty low-bit-first bits on each row.
 * CAMSV has already unpacked the CSI-2 wire format. */
static unsigned cell(const uint8_t *row, unsigned x) {
  unsigned bit=x*20;
  const uint8_t *p=row+(bit>>3);
  return (p[0] | (p[1] << 8) | (p[2] << 16)) >> (bit&7);
}

/* 816 x 612 Bayer cells to 480 x 360. One output pixel covers exactly
 * 17/10 cells on each axis. Accumulate linear light before the sRGB
 * transfer. This is not a replacement for the sensor's color matrix. */
/* Dark-frame means for the R1 HI846 1632 x 1224 GBRG mode, expressed
 * in RAW10 code units scaled by 64. Source: haretic HI846 CC0 calibration.
 * Apply at the mosaic, before mixing green sites or encoding sRGB. */
enum { IN=10, OUT=17, AREA=OUT*OUT, CODE_SCALE=64, WHITE=1023*CODE_SCALE,
       BLACK_R=4107, BLACK_GR=4083, BLACK_GB=4107, BLACK_B=4082 };
_Static_assert(R1_WIDTH*OUT==R1_PITCH*4 && R1_HEIGHT*OUT==R1_LINES*5,
               "Expected 1632 x 1224 packed RAW10");
struct span {unsigned first, count, weight[3];};
static struct span footprint(unsigned index) {
  unsigned start=index*OUT;
  struct span span={start/IN,0,{0}};
  unsigned remain=OUT;
  while(remain) {
    unsigned width=IN-start%IN;
    if(width>remain) width=remain;
    span.weight[span.count++]=width;
    start+=width;
    remain-=width;
  }
  return span;
}
static unsigned signal(unsigned sensor, unsigned black) {
  unsigned level=(sensor&1023)*CODE_SCALE;
  return level>black ? level-black : 0;
}
static unsigned linear_index(unsigned sum, unsigned full_scale) {
  return (unsigned)(((uint64_t)sum*1023+full_scale/2)/full_scale);
}
int r1_preview(const uint8_t *raw, size_t bytes, size_t pitch, uint32_t *rgba,
               size_t pixels) {
  const size_t count=R1_WIDTH*R1_HEIGHT;
  if (!raw || !rgba || pitch < R1_PITCH || pitch % 4 ||
      bytes / pitch < R1_LINES || pixels < count ||
      ((uintptr_t)rgba%_Alignof(uint32_t))) return 0;
  uintptr_t a=(uintptr_t)raw,b=(uintptr_t)rgba;
  if (a<=b ? b-a<pitch*R1_LINES : a-b<count*sizeof(*rgba)) return 0;
  struct span columns[R1_WIDTH];
  for(unsigned x=0;x<R1_WIDTH;x++) columns[x]=footprint(x);
  uint8_t levels[1024];
  for(unsigned i=0;i<sizeof levels;i++) {
    double linear=(double)i/1023;
    double encoded=linear<=0.0031308 ? 12.92*linear : 1.055*pow(linear,1.0/2.4)-0.055;
    levels[i]=(uint8_t)(encoded*255+0.5);
  }
  for(unsigned y=0;y<R1_HEIGHT;y++) {
    struct span rows=footprint(y);
    for(unsigned x=0;x<R1_WIDTH;x++) {
      unsigned red=0,green=0,blue=0;
      const struct span *cols=&columns[x];
      for(unsigned j=0;j<rows.count;j++) {
        const uint8_t *top=raw+2*(rows.first+j)*pitch;
        for(unsigned i=0;i<cols->count;i++) {
          unsigned w=rows.weight[j]*cols->weight[i];
          unsigned t=cell(top,cols->first+i),u=cell(top+pitch,cols->first+i);
          red+=w*signal(u,BLACK_R);
          green+=w*(signal(t,BLACK_GB)+signal(u>>10,BLACK_GR));
          blue+=w*signal(t>>10,BLACK_B);
        }
      }
      *rgba++=0xff000000u | levels[linear_index(red,AREA*(WHITE-BLACK_R))] |
              (levels[linear_index(green,AREA*(2*WHITE-BLACK_GB-BLACK_GR))]<<8) |
              (levels[linear_index(blue,AREA*(WHITE-BLACK_B))]<<16);
    }
  }
  return 1;
}
