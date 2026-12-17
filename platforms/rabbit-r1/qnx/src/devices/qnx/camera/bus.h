#ifndef R1_CAMERA_BUS_H
#define R1_CAMERA_BUS_H
#include <stddef.h>
#include <stdint.h>

enum { R1_CAM_I2C2_BASE = 0x11009000, R1_CAM_I2C2_BYTES = 4096 };
enum r1_bus_result {
  R1_BUS_OK, R1_BUS_DISABLED, R1_BUS_INVALID, R1_BUS_UNAVAILABLE,
  R1_BUS_BUSY, R1_BUS_CONFIG, R1_BUS_TIMEOUT, R1_BUS_ERROR,
  R1_BUS_FIFO, R1_BUS_RETIRED
};

/* One fresh, zero-initialized lease per exclusive claim. Single worker.
 * The owner supplies a verified device mapping, stable clocks, 400 kHz
 * open-drain timing, polling mode (IRQ mask zero) and a powered sensor.
 * ready returns 1 while all guarantees hold. now_us is monotonic and
 * returns UINT64_MAX on failure. Both callbacks must be bounded.
 * Keep clocks and mapping pinned through each call. If retired stays set,
 * retain exclusion until independent recovery, even on normal CAMSV finish. */
struct r1_cam_bus {
  volatile uint8_t *base;
  uint64_t physical;
  size_t bytes;
  void *ctx;
  int (*ready)(void *);
  uint64_t (*now_us)(void *);
  unsigned retired;
};

/* r1_cam_owner.i2c signature. Pass a struct r1_cam_bus as context, or
 * forward from the board owner. tx is the big-endian wire representation
 * from capture.c. Only a successful read changes *rx. */
int r1_cam_i2c2(void *ctx, uint8_t addr7, const uint8_t *tx, unsigned n,
                uint8_t *rx, unsigned timeout_us);
int r1_amp_i2c0(struct r1_cam_bus *,uint8_t,uint8_t,uint8_t *);
#endif
