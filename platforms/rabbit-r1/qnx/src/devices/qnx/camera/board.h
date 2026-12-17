#ifndef R1_CAMERA_BOARD_H
#define R1_CAMERA_BOARD_H
#include "bus.h"
#include "dma.h"
#include "irq.h"
#include "power.h"
#include "receiver.h"

/* Before this call the board service holds an exclusive, thermally
 * admitted lease with domain, bus, pads and IRQ route prepared. Supply
 * the live DT in route, reset-state register banks and raw clock and rail
 * votes in supply. The adapter wraps tg0 to prepare the receiver.
 * Zero initialize for each lease. One worker and one attempt per lease.
 * A quarantined lease must remain live for board recovery. Otherwise
 * release the domain (including digital reset) even on a clean failure. */
struct r1_camera_board {
  struct motor *motor;
  /* Supply initial_io only on the first lease after acquiring the pins.
   * Keep the motor and pin lease alive between shots or discard both.
   * A partial move is terminal until independent board recovery. */
  struct r1_swivel_io *initial_io;
  const struct r1_thermal *temperatures;
  int (*sample_thermal)(void *,struct r1_thermal *);
  void *thermal_ctx;
  uint64_t (*monotonic_ms)(void);
  int facing;
  struct r1_power_owner supply;
  struct r1_cam_bus bus;
  struct r1_cam_m4u m4u;
  struct r1_irq_route route;
  volatile uint32_t *camsv;
  struct r1_receiver rx;

  struct r1_camera_power power;
  struct r1_cam_irq irq;
  struct r1_dma dma;
  int used, quarantined, receiver_result;
};
enum r1_cam_result r1_board_capture(struct r1_camera_board *, uint32_t *, size_t);
#endif
