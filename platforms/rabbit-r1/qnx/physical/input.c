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

enum {
  WHEEL_STEP_DEG = 30,
  WHEEL_IDLE_MS = 50,
  WHEEL_ACTIVE_MS = 20,
  WHEEL_SETTLE_MS = 400,
  WHEEL_SAMPLE_GAP_MS = 250
};

unsigned r1_wheel_interval_ms(const struct r1_wheel *w, uint64_t ms) {
  return w && w->valid && ms >= w->moved_ms && ms - w->moved_ms < WHEEL_SETTLE_MS
             ? WHEEL_ACTIVE_MS : WHEEL_IDLE_MS;
}

int r1_och1970(struct r1_wheel *w, uint64_t ms, const uint8_t *report, size_t bytes) {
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
  /* Both axes determine the angle. No guessed fixed magnetic amplitude. */
  double angle = atan2((double)x, (double)z) * 57.29577951308232;
  double delta = 0;
  if (w->valid)
    delta = remainder(angle - w->previous, 360.);
  if (!w->valid || ms < w->sampled_ms || ms - w->sampled_ms >= WHEEL_SAMPLE_GAP_MS ||
      fabs(delta) >= 179.5) {
    *w = (struct r1_wheel){.previous = angle, .motion_angle = angle, .sampled_ms = ms,
                            .moved_ms = ms, .valid = 1};
    return 0;
  }
  w->previous = angle;
  w->sampled_ms = ms;
  if (fabs(remainder(angle - w->motion_angle, 360.)) >= 2.) {
    w->motion_angle = angle;
    w->moved_ms = ms;
  } else if (ms - w->moved_ms >= WHEEL_SETTLE_MS) {
    /* Do not carry a stopped partial step into the next gesture. */
    w->remainder_deg = 0;
    return 0;
  }
  w->remainder_deg += delta;
  int steps = (int)(w->remainder_deg / WHEEL_STEP_DEG);
  w->remainder_deg -= steps * WHEEL_STEP_DEG;
  /* Never queue a catch-up burst after an ambiguous or unusually fast sample. */
  if (steps > R1_WHEEL_MAX_STEPS)
    return R1_WHEEL_MAX_STEPS;
  if (steps < -R1_WHEEL_MAX_STEPS)
    return -R1_WHEEL_MAX_STEPS;
  return steps;
}

int r1_wheel_dispatch(int *queued, int detected) {
  if (!queued)
    return 0;
  if (detected > R1_WHEEL_MAX_STEPS)
    detected = R1_WHEEL_MAX_STEPS;
  if (detected < -R1_WHEEL_MAX_STEPS)
    detected = -R1_WHEEL_MAX_STEPS;
  if ((detected > 0 && *queued < 0) || (detected < 0 && *queued > 0))
    *queued = 0;
  int pending = *queued + detected;
  if (pending > R1_WHEEL_MAX_STEPS)
    pending = R1_WHEEL_MAX_STEPS;
  if (pending < -R1_WHEEL_MAX_STEPS)
    pending = -R1_WHEEL_MAX_STEPS;
  int direction = (pending > 0) - (pending < 0);
  *queued = pending - direction;
  return direction;
}
