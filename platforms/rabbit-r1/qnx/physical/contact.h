#ifndef R1_CONTACT_H
#define R1_CONTACT_H
#include <stdint.h>

/* Group active-low interrupt pulses into one contact. No X/Y inference.
 * Caller supplies monotonic milliseconds and normalized samples. */
struct contact {
  uint64_t last_low, first_idle;
  int idle, ready, active;
};

static inline int contact_sample(struct contact *c, uint64_t ms, int low) {
  if (!c->ready) {
    if (low) {
      c->idle = 0;
    } else if (!c->idle) {
      c->idle = 1;
      c->first_idle = ms;
    } else if (ms - c->first_idle >= 500) {
      c->ready = 1;
    }
    return 0;
  }
  if (low) {
    c->last_low = ms;
    c->active = 1;
  } else if (c->active && ms - c->last_low >= 250) {
    c->active = 0;
    return 1;
  }
  return 0;
}
#endif
