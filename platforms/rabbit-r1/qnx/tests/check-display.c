#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../physical/console-plane.h"

static unsigned char mask[64 * 60];
static unsigned char *tail, *original;
static void render(size_t at, unsigned bytes, uint32_t paper, uint32_t ink) {
  for (unsigned i = 0; i < R1_CONSOLE_PIXELS; ++i) {
    unsigned pixel = mask[i / 8] & (128 >> (i % 8)) ? ink : paper;
    if (bytes == 4) ((uint32_t *)(tail + at))[i] = pixel;
    else ((uint16_t *)(tail + at))[i] = (uint16_t)pixel;
  }
}

/* The physical panel showed three opaque text strips, separated by
 * transparent pixels through which the QNX display was visible. */
static void strips(unsigned bytes, unsigned pitch, unsigned inverted) {
  unsigned at = 480 * 320 * bytes + 64;
  unsigned paper = bytes == 2 ? 1 : 0xff000000;
  unsigned ink = bytes == 2 ? 0xffff : 0xffffffff;
  memset(tail, 0xa5, R1_AUX_BYTES);
  for (unsigned y = 0; y < 64; ++y) {
    unsigned widths[] = {96, 0, 400, 272};
    unsigned width = widths[y / 16];
    for (unsigned x = 0; x < 480; ++x) {
      unsigned lit = mask[y * 60 + x / 8] & (128 >> (x % 8));
      unsigned pixel = x < width ? (lit ? ink : paper) : 0;
      /* Unrelated content in an unprinted area must survive. */
      if (x == 235 && y == 18) pixel = 0x4321;
      unsigned i = inverted ? (63 - y) * pitch + (479 - x) : y * pitch + x;
      if (bytes == 4) ((uint32_t *)(tail + at))[i] = pixel;
      else ((uint16_t *)(tail + at))[i] = (uint16_t)pixel;
    }
  }
  struct r1_console match;
  memcpy(original, tail, R1_AUX_BYTES);
  assert(r1_console_find(tail, R1_AUX_BYTES, &match));
  assert(match.bytes == bytes && match.pitch == pitch && match.inverted == inverted);
  assert(match.offset == at && match.clear == 0 && match.paper == paper);
  size_t span = (63 * pitch + 480) * bytes;
  size_t pos = at + (inverted ? 61 * pitch + 476 : 2 * pitch + 3) * bytes;
  tail[pos] ^= 1;
  assert(!r1_console_release(tail + at, span, &match));
  assert(!r1_console_find(tail, R1_AUX_BYTES, &match));
  tail[pos] ^= 1;
  assert(!memcmp(original, tail, R1_AUX_BYTES));
  assert(r1_console_find(tail, R1_AUX_BYTES, &match));
  assert(r1_console_release(tail + at, span, &match));
  for (unsigned y = 0; y < 64; ++y) {
    unsigned widths[] = {96, 0, 400, 272};
    unsigned width = widths[y / 16];
    unsigned i = inverted ? (63 - y) * pitch + 480 - width : y * pitch;
    memset(original + at + i * bytes, 0, width * bytes);
  }
  assert(!memcmp(original, tail, R1_AUX_BYTES));
  assert(!r1_console_find(tail, R1_AUX_BYTES, &match));
}

int main(int argc, char **argv) {
  assert(argc == 3);
  tail = malloc(R1_AUX_BYTES);
  original = malloc(R1_AUX_BYTES);
  assert(tail && original);
  struct r1_console match;
  for (int variant = 1; variant < 3; ++variant) {
    FILE *f = fopen(argv[variant], "rb");
    assert(f && fread(mask, 1, sizeof mask, f) == sizeof mask && fgetc(f) == EOF);
    fclose(f);
    for (unsigned bytes = 2; bytes <= 4; bytes += 2) {
      for (unsigned pitch = 480; pitch <= 512; pitch += 32)
        for (unsigned inv = 0; inv <= 1; ++inv) strips(bytes, pitch, inv);
      const unsigned span = R1_CONSOLE_PIXELS * bytes;
      for (unsigned at = 0; at <= R1_AUX_BYTES - span;) {
        memset(tail, 0xa5, R1_AUX_BYTES);
        assert(!r1_console_find(tail, R1_AUX_BYTES, &match));
        unsigned paper = bytes == 2 ? 0x1234u : 0xff000000u;
        unsigned ink = bytes == 2 ? 0xffffu : 0xffffffffu;
        render(at, bytes, paper, ink);
        memcpy(original, tail, R1_AUX_BYTES);
        assert(!r1_console_find(NULL, R1_AUX_BYTES, &match));
        assert(!r1_console_find(tail, R1_AUX_BYTES - 1, &match));
        assert(!r1_console_find(tail + 1, R1_AUX_BYTES, &match));
        assert(r1_console_find(tail, R1_AUX_BYTES, &match));
        assert(match.offset == at && match.bytes == bytes && match.paper == paper);
        assert(!r1_console_release(tail + at, span - 1, &match));
        assert(!memcmp(original, tail, R1_AUX_BYTES));
        tail[at + span - 1] ^= 1;
        assert(!r1_console_find(tail, R1_AUX_BYTES, &match));
        assert(!r1_console_release(tail + at, span, &match));
        tail[at + span - 1] ^= 1;
        assert(!memcmp(original, tail, R1_AUX_BYTES));
        assert(r1_console_release(tail + at, span, &match));
        assert(!r1_console_release(tail + at, span, &match));
        for (unsigned i = 0; i < span; i += bytes)
          assert(r1_console_pixel(tail + at, bytes, i / bytes) == paper);
        assert(!memcmp(tail, original, at));
        assert(!memcmp(tail + at + span, original + at + span, R1_AUX_BYTES - at - span));
        if (at == R1_AUX_BYTES - span) break;
        at = at == 0 ? 1024 : at == 1024 ? 480 * 320 * bytes : R1_AUX_BYTES - span;
      }
      render(0, bytes, 0, 0xffff);
      render(span, bytes, 0, 0xffff);
      assert(!r1_console_find(tail, R1_AUX_BYTES, &match));
    }
  }
  free(original);
  free(tail);
  puts("PASS console handoff: 16/32 bpp, opaque strips, both bit orders, 480/512 pitch, upright/inverted, edge ranges, "
       "bad sizes, ambiguity, revalidation and idempotence");
}
