// SPDX-License-Identifier: Apache-2.0
#include "input.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void pack(uint8_t *p, int value) {
  unsigned raw = (uint16_t)value;
  p[0] = (uint8_t)(raw >> 8);
  p[1] = (uint8_t)raw;
}

static int sample(struct r1_wheel *wheel, uint64_t ms, double degrees, double amplitude) {
  const double radians = degrees * 0.017453292519943295;
  uint8_t xyz[8] = {0};
  pack(xyz + 2, (int)lround(amplitude * sin(radians)));
  pack(xyz + 6, (int)lround(amplitude * cos(radians)));
  return r1_och1970(wheel, ms, xyz, sizeof xyz);
}

int main(void) {
  struct r1_wheel wheel = {0};

  /* Keep the remainder on fast spins, even as field amplitude changes. */
  assert(sample(&wheel, 0, 0, 7000) == 0);
  assert(sample(&wheel, 20, 77, 4200) == 2);
  assert(sample(&wheel, 40, 91, 5800) == 1);
  assert(sample(&wheel, 60, 91, 9000) == 0);
  assert(sample(&wheel, 80, 25, 5000) == -2);
  assert(r1_wheel_interval_ms(&wheel, 80) < r1_wheel_interval_ms(&wheel, 480));

  /* No long turn is invented at the signed-angle seam or a half-turn jump. */
  wheel = (struct r1_wheel){0};
  assert(sample(&wheel, 0, 172, 7200) == 0);
  assert(sample(&wheel, 20, -155, 7200) == 1);
  assert(sample(&wheel, 40, 153, 7200) == -1);
  assert(sample(&wheel, 60, -27, 7200) == 0);
  assert(sample(&wheel, 80, -26, 7200) == 0);

  /* A partial detent must not launch the next gesture after a pause. */
  wheel = (struct r1_wheel){0};
  assert(sample(&wheel, 0, 0, 7200) == 0);
  assert(sample(&wheel, 20, 26, 7200) == 0);
  for (unsigned ms = 40; ms <= 440; ms += 20)
    assert(sample(&wheel, ms, 26, 7200) == 0);
  assert(sample(&wheel, 460, 34, 7200) == 0);
  assert(sample(&wheel, 480, 58, 7200) == 1);

  /* An invalid/missed read or clock discontinuity cannot replay old motion. */
  assert(r1_och1970(&wheel, 500, NULL, 0) == 0);
  assert(sample(&wheel, 520, 173, 7200) == 0);
  assert(sample(&wheel, 900, 7, 7200) == 0);
  assert(sample(&wheel, 900, 179, 7200) == R1_WHEEL_MAX_STEPS);
  assert(sample(&wheel, 2, 38, 7200) == 0);
  assert(sample(&wheel, 22, 55, 0) == 0);
  assert(sample(&wheel, 42, -90, 7200) == 0);
  int pending = 0;
  assert(r1_wheel_dispatch(&pending, 3) == 1 && pending == 2);
  assert(r1_wheel_dispatch(&pending, 0) == 1 && pending == 1);
  assert(r1_wheel_dispatch(&pending, -3) == -1 && pending == -2);
  assert(r1_wheel_dispatch(&pending, 0) == -1 && pending == -1);
  assert(r1_wheel_dispatch(&pending, 0) == -1 && pending == 0);
  assert(r1_wheel_dispatch(&pending, 0) == 0);
  assert(r1_wheel_dispatch(&pending, 42) == 1 && pending == R1_WHEEL_MAX_STEPS - 1);
  assert(r1_wheel_dispatch(&pending, 3) == 1 && pending == R1_WHEEL_MAX_STEPS - 1);
  puts("PASS R1 detents, reversal, wrap, variable amplitude, rest, dropped samples and burst dispatch");
}
