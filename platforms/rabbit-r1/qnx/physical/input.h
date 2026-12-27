#ifndef R1_INPUT_H
#define R1_INPUT_H
#include <stddef.h>
#include <stdint.h>

/* Decode complete samples only. A failed read is distinct from a release. */
struct r1_point {
    unsigned x, y, width, id, active;
};
struct r1_touch {
    struct r1_point points[2];
    unsigned        count;
};
int r1_cst328(struct r1_touch *, const uint8_t *first, size_t bytes, const uint8_t *extra,
              size_t more);
enum {
    R1_WHEEL_MAX_STEPS = 5
};
struct r1_wheel {
    double   previous, motion_angle, remainder_deg;
    uint64_t sampled_ms, moved_ms;
    int      valid;
};
/* Positive steps represent KEY_DOWN. Invalid or stale reads re-anchor silently. */
int      r1_och1970(struct r1_wheel *, uint64_t ms, const uint8_t *report, size_t bytes);
unsigned r1_wheel_interval_ms(const struct r1_wheel *, uint64_t ms);
/* Drain one detent per board pump. A reversal replaces undelivered old motion. */
int r1_wheel_dispatch(int *queued, int detected);
#endif
