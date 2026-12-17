#ifndef R1_SENSORS_H
#define R1_SENSORS_H
#include "input.h"

/* One polling thread, monotonic milliseconds. Only 1 publishes a fresh
 * report (including a zero-contact release). 0 means no report. On -1
 * interrupt the current gesture. Check *steps independently on every call.
 * R1_PHYSICAL requires exclusive R1 I2C4/6 and GPIO0 access.
 * No hardware access in the default build. */
int r1_sensors(uint64_t ms, struct r1_touch *touch, int *steps);

/* Snapshot from the polling thread. Each port retains its own last result.
 * stage is P (pointer), R (read), A (acknowledgement) or W (wheel). */
struct r1_sensor_status {
  const char *reason;
  unsigned value;
  char stage;
};
struct r1_sensor_status r1_sensor_status(int wheel);

/* Last idle AP configuration captured without draining either FIFO. */
struct r1_column_stats {
  unsigned mode, output, high, falling, sampled;
};
struct r1_column_stats r1_column(void);
/* Last validated single contact and first wheel NACK pin snapshot. */
struct r1_observation {
  unsigned contacts, releases, x, y;
  unsigned samples, forward, backward, late;
  unsigned sampled, mode, output, latch, level;
};
struct r1_observation r1_observation(void);
struct r1_setup {
  unsigned parent, high, low, divider, pins;
  int present;
  unsigned hs, timeout, ext, delay;
};
struct r1_setup r1_sensor_setup(int wheel);

#ifdef R1_SENSOR_TEST
/* Test transport uses physical offsets but never maps hardware. */
uint32_t r1_test_read(uint32_t base, unsigned offset);
void r1_test_write(uint32_t base, unsigned offset, uint16_t value);
uint64_t r1_test_us(void);
void r1_test_reset(void);
#ifdef R1_WHEEL_STARTUP
void r1_test_cold_start(void);
#endif
#endif
#endif
