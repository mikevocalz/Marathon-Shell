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
  unsigned count;
};
int r1_cst328(struct r1_touch *, const uint8_t *first, size_t bytes,
              const uint8_t *extra, size_t more);
struct r1_wheel {
  double anchor;
  int valid;
};
/* Return the signed number of 30 degree steps. Positive denotes KEY_DOWN. */
int r1_och1970(struct r1_wheel *, const uint8_t *report, size_t bytes);
#endif
