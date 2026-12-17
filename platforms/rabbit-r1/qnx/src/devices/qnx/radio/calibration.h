#ifndef MARATHON_CALIBRATION_H
#define MARATHON_CALIBRATION_H
#include <stdint.h>
#include <stddef.h>
/* A per-device RAM copy. No factory identifiers, filesystem writes or RF
 * authorization. The regulatory domain must be set separately by the driver. */
struct r1_calibration { uint8_t bytes[2050]; };
int r1_calibration_copy(struct r1_calibration *, const uint8_t *, size_t);
#endif
