#include "input.h"
#include <math.h>

int r1_cst328(struct r1_touch *out, const uint8_t *first, size_t bytes,
              const uint8_t *extra, size_t more) {
  if (!out)
    return 0;
  *out = (struct r1_touch){0};
  if (!first || bytes != 7 || first[6] != 0xab || first[0] == 0xab ||
      first[5] == 0x80)
    return 0;
  unsigned count = first[5] & 0x7f;
  size_t need = count == 2 ? (first[5] & 0x80 ? 8u : 6u) : 0;
  if (count > 2 || more != need ||
      (need && (!extra || extra[need - 1] != 0xab)))
    return 0;
  struct r1_touch sample = {.count = count};
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *p = i ? extra : first;
    unsigned state = (p[0] >> 1) & 7;
    struct r1_point point = {(p[1] << 4) | (p[3] >> 4),
                             (p[2] << 4) | (p[3] & 15), p[4] >> 3, p[0] >> 4,
                             state == 3};
    if (point.id >= 5 || (state != 0 && state != 3) || point.x >= 480 || point.y >= 640 ||
        (i && point.id == sample.points[0].id))
      return 0;
    sample.points[i] = point;
  }
  *out = sample;
  return 1;
}

static int axis(const uint8_t *p) {
  int v = p[0] * 256 + p[1];
  return v >= 32768 ? v - 65536 : v;
}

int r1_och1970(struct r1_wheel *w, const uint8_t *report, size_t bytes) {
  if (!w)
    return 0;
  if (!report || bytes != 8) {
    w->valid = 0;
    return 0;
  }
  int x = axis(report + 2), z = axis(report + 6);
  if ((!x && !z) || (x == -1 && z == -1)) {
    w->valid = 0;
    return 0;
  }
  double angle = asin(fmax(-1., fmin(1., x / 7200.))) * 57.29577951308232;
  if (z < 0)
    angle = 180. - angle;
  if (!w->valid) {
    w->anchor = angle;
    w->valid = 1;
    return 0;
  }
  double delta = remainder(angle - w->anchor, 360.);
  if (fabs(delta) >= 179.99) {
    w->anchor = angle;
    return 0;
  }
  /* Rabbit emits one directional key per sample and resets the
   * reference angle to this reading, dropping excess rotation. */
  if (fabs(delta) < 30.) return 0;
  w->anchor = angle;
  return delta > 0 ? 1 : -1;
}
