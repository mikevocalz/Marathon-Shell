#ifndef R1_SIDEKEY_H
#define R1_SIDEKEY_H
#include <stdint.h>

enum r1_key_event { R1_KEY_IDLE, R1_KEY_HOLD, R1_KEY_CLICK, R1_KEY_DOWN, R1_KEY_FAULT,
                    R1_KEY_BRIEF };
#if defined(R1_SIDEKEY_PHYSICAL) || defined(R1_SIDEKEY_TEST)
#if defined(R1_POWER_SAMPLES)
#include "battery.h"
const struct r1_battery *r1_battery_state(void);
#endif
struct r1_key_stats {
  unsigned level, presses, clicks, max_gap, faults, matrix_presses;
  unsigned matrix_low;
  unsigned seen_single, seen_extra, seen_both;
  char matrix;
};
struct r1_key_stats r1_key_stats(void);
#endif
/* One board worker, monotonic milliseconds, poll about every 20-50 ms.
 * r1_key_event emits distinct edges, completed clicks and holds. A held key on startup
 * must first be released. No MMIO unless built with R1_SIDEKEY_PHYSICAL for
 * a qualified R1 with sole ownership of the already-running WACS2 channel. */
enum r1_key_event r1_key_event(uint64_t ms);
static inline int r1_sidekey(uint64_t ms) {
  return r1_key_event(ms) == R1_KEY_HOLD;
}
#endif
