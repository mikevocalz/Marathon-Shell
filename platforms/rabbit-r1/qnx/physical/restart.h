#ifndef R1_RESTART_H
#define R1_RESTART_H
#include <stdint.h>

/* RAM-only desktop. A burst opens a prompt, never restarts on its own.
 * Confirm with two distinct contacts after a quiet period. A third cancels.
 * A stalled UI must not commit a stale request. */
enum restart_state {
  R1_NORMAL,
  R1_PAUSE,
  R1_CONFIRM,
  R1_SECOND,
  R1_CANCEL_WINDOW,
  R1_REQUEST
};
struct restart_input {
  enum restart_state state;
  unsigned count;
  uint64_t last;
};
static inline enum restart_state r1_restart_input(struct restart_input *r,
                                                  uint64_t now, int tap) {
  uint64_t gap = now - r->last;
  if (now < r->last ||
      (r->state != R1_NORMAL && r->state != R1_REQUEST && gap >= 5000)) {
    *r = (struct restart_input){0};
    return R1_NORMAL;
  }
  switch (r->state) {
  case R1_NORMAL:
    if (!tap)
      break;
    r->count = (gap > 900 || gap < 300) ? 1 : r->count + 1;
    r->last = now;
    if (r->count == 5)
      r->state = R1_PAUSE;
    break;
  case R1_PAUSE:
    if (tap)
      *r = (struct restart_input){0};
    else if (gap >= 1500) {
      r->state = R1_CONFIRM;
      r->last = now;
    }
    break;
  case R1_CONFIRM:
    if (tap) {
      r->state = R1_SECOND;
      r->last = now;
    }
    break;
  case R1_SECOND:
    if (gap > 1600 || (tap && gap < 350))
      *r = (struct restart_input){0};
    else if (tap) {
      r->state = R1_CANCEL_WINDOW;
      r->last = now;
    }
    break;
  case R1_CANCEL_WINDOW:
    if (tap)
      *r = (struct restart_input){0};
    else if (gap >= 3500)
      r->state = R1_REQUEST;
    break;
  case R1_REQUEST:
    break;
  }
  return r->state;
}
#endif
