#ifndef R1_CONSOLE_PLANE_H
#define R1_CONSOLE_PLANE_H

#include <stddef.h>
#include <stdint.h>

/* The loader checked the exact MT6765 no-map display reservation. The
 * auxiliary view starts after the live 480 x 640 BGRA frame. This handoff
 * runs only once QNX has posted a frame, after the loader has finished. */
enum {
  R1_SCANOUT_BYTES = 480 * 640 * 4,
  R1_AUX_BYTES = 0x420000 - R1_SCANOUT_BYTES,
  R1_CONSOLE_PIXELS = 480 * 64,
  R1_CONSOLE_INK = 2320
};

struct r1_console {
  size_t offset;
  unsigned bytes, pitch, inverted;
  uint32_t paper, ink, clear;
};

static inline uint32_t r1_console_pixel(const volatile void *data, unsigned bytes,
                                        size_t i) {
  return bytes == 2 ? ((const volatile uint16_t *)data)[i]
                    : ((const volatile uint32_t *)data)[i];
}

static inline size_t r1_console_index(const struct r1_console *c,
                                      unsigned x, unsigned y) {
  return c->inverted ? (63 - y) * c->pitch + 479 - x : y * c->pitch + x;
}

static inline uint32_t r1_console_read(const volatile void *data,
                                       const struct r1_console *c,
                                       unsigned x, unsigned y) {
  return r1_console_pixel(data, c->bytes, r1_console_index(c, x, y));
}

static inline unsigned r1_console_width(unsigned y) {
  /* Three lines of 8 x 16 character cells and an empty separator. */
  static const unsigned widths[] = {96, 0, 400, 272};
  return widths[y / 16];
}

/* Match every glyph bit in the three printed lines in either stock font
 * bit order. A printed cell can have opaque backing even when the rest of
 * the overlay is transparent. Take the clear value from the unprinted
 * margin, never from the first character. No font is bundled. */
static int r1_console_matches(const volatile void *data, struct r1_console *c) {
  uint32_t paper = r1_console_read(data, c, 0, 0);
  uint32_t ink = r1_console_read(data, c, 3, 2);
  if (ink == paper || r1_console_read(data, c, 0, 2) != paper ||
      r1_console_read(data, c, 4, 2) != ink) return 0;
  uint32_t clear = r1_console_read(data, c, 479, 63);
  if (clear == ink) return 0;

  uint64_t hash = UINT64_C(0xcbf29ce484222325);
  unsigned count = 0;
  for (unsigned y = 0; y < 64; ++y) {
    unsigned width = r1_console_width(y);
    for (unsigned x = 0; x < width; x += 8) {
      unsigned mask = 0;
      for (unsigned bit = 0; bit < 8; ++bit) {
        uint32_t value = r1_console_read(data, c, x + bit, y);
        if (value != paper && value != ink && value != clear) return 0;
        mask = (mask << 1) | (value == ink);
        count += value == ink;
      }
      hash = (hash ^ mask) * UINT64_C(0x100000001b3);
    }
    /* Check the uninterrupted right edge independently of line length.
     * Don't sample pitch padding or clear any pixels outside the cells. */
    for (unsigned x = 400; x < 480; ++x)
      if (r1_console_read(data, c, x, y) != clear) return 0;
  }
  if (count != R1_CONSOLE_INK ||
      (hash != UINT64_C(0xa9281d295a736b4b) &&
       hash != UINT64_C(0x61cebd8caea44b31))) return 0;
  c->paper = paper;
  c->ink = ink;
  c->clear = clear;
  return 1;
}

static inline size_t r1_console_span(const struct r1_console *c) {
  return (63u * c->pitch + 480u) * c->bytes;
}

static int r1_console_find(const volatile void *tail, size_t length,
                           struct r1_console *found) {
  if (!tail || !found || length != R1_AUX_BYTES || (uintptr_t)tail % 4) return 0;
  int matches = 0;
  const volatile uint8_t *base = (const volatile uint8_t *)tail;
  for (unsigned bytes = 2; bytes <= 4; bytes += 2) {
    for (unsigned pitch = 480; pitch <= 512; pitch += 32) {
      for (unsigned inverted = 0; inverted <= 1; ++inverted) {
        struct r1_console c = {.bytes = bytes, .pitch = pitch, .inverted = inverted};
        size_t span = r1_console_span(&c);
        /* A whole scan line at either pitch is a multiple of 64 bytes. */
        for (size_t offset = 0; offset <= length - span; offset += 64) {
          if (!r1_console_matches(base + offset, &c)) continue;
          if (++matches != 1) return 0;
          c.offset = offset;
          *found = c;
        }
      }
    }
  }
  return matches == 1;
}

/* Revalidate through the narrowly mapped writable view before any store. */
static int r1_console_release(volatile void *region, size_t size,
                              const struct r1_console *found) {
  if (!region || !found || (found->bytes != 2 && found->bytes != 4) ||
      (found->pitch != 480 && found->pitch != 512) || found->inverted > 1 ||
      (uintptr_t)region % found->bytes || size != r1_console_span(found) ||
      found->offset > R1_AUX_BYTES - size || found->offset % 64) return 0;
  struct r1_console check = *found;
  if (!r1_console_matches(region, &check) || check.ink != found->ink ||
      check.paper != found->paper || check.clear != found->clear) return 0;
  for (unsigned y = 0; y < 64; ++y) {
    for (unsigned x = 0; x < r1_console_width(y); ++x) {
      size_t i = r1_console_index(found, x, y);
      if (r1_console_pixel(region, found->bytes, i) == found->clear) continue;
      if (found->bytes == 2)
        ((volatile uint16_t *)region)[i] = (uint16_t)found->clear;
      else
        ((volatile uint32_t *)region)[i] = found->clear;
    }
  }
  return 1;
}
#endif
