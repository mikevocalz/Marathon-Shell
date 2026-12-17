#include "board.h"
#include "motor.h"
#include "motor-gpio.h"
#include "../power/thermal.h"

#if !defined(R1_CAMERA_BOARD) && !defined(R1_BOARD_MODEL)
enum r1_cam_result r1_board_capture(struct r1_camera_board *b, uint32_t *out, size_t count) {
  (void)b; (void)out; (void)count;
  return R1_CAM_DISABLED;
}
#else
#if defined(R1_CAMERA_BOARD) && (!defined(__QNXNTO__) || !defined(__aarch64__) || \
  defined(R1_BOARD_MODEL) || !defined(R1_CAMERA_DMA) || !defined(R1_CAMERA_POWER) || \
  !defined(R1_CAMSV_IRQ) || !defined(R1_CAM_I2C2) || !defined(R1_CAMSV_CAPTURE))
#error Board capture requires all physical QNX AArch64 drivers
#endif
typedef struct r1_camera_board Board;

static int delay(void *ctx, unsigned us) {
  Board *b = ctx;
  return b->supply.delay_us(b->supply.ctx, us);
}
static int clock_vote(void *ctx, unsigned hz, int enable, unsigned us) {
  Board *b = ctx;
  struct r1_power_owner *s = &b->supply;
  if (!enable && r1_receiver_stop(&b->rx)) return -1;
  int rc = s->tg0(s->ctx, hz, enable, us);
  if (rc || !enable) return rc;
  b->receiver_result = r1_receiver_prepare(&b->rx);
  if (!b->receiver_result) return 0;
  if (r1_receiver_stop(&b->rx) || s->tg0(s->ctx, hz, 0, us)) return -1;
  return 1;
}
static int rail_vote(void *ctx, uint32_t provider, unsigned uv, int enable, unsigned us) {
  Board *b = ctx;
  return b->supply.rail(b->supply.ctx, provider, uv, enable, us);
}
static void finish(void *ctx, int quarantine) {
  Board *b = ctx;
  /* Do not drop prerequisites after an uncertain teardown. */
  if (quarantine || b->bus.retired || b->dma.quarantined || b->power.quarantined ||
      b->receiver_result == R1_RX_QUARANTINE || r1_irq_close(&b->irq) ||
      r1_receiver_stop(&b->rx) || r1_power_off(&b->power) ||
      r1_dma_close(&b->dma, 0))
    b->quarantined = 1;
}
static int claim(void *ctx, struct r1_cam_memory *m) {
  Board *b = ctx;
  struct r1_power_owner s = b->supply;
  const struct r1_irq_route *r = &b->route;
  if (!b->camsv || b->camsv != r->camsv || !s.tg0 || !s.rail || !s.delay_us ||
      !b->bus.ready || !b->bus.now_us || !b->bus.base || b->bus.retired ||
      b->bus.physical != R1_CAM_I2C2_BASE || b->bus.bytes < R1_CAM_I2C2_BYTES ||
      r1_irq_verify_fdt(r->tree, r->tree_bytes) ||
      r1_power_rails_fdt(&s.rails, r->tree, r->tree_bytes)) return -1;
  b->receiver_result = r1_receiver_trim_fdt(&b->rx.trim, r->tree, r->tree_bytes);
  if (b->receiver_result) return -1;
  s.ctx = b;
  s.tg0 = clock_vote;
  s.rail = rail_vote;
  s.delay_us = delay;
  b->rx.ctx = b;
  b->rx.delay_us = delay;
  m->camsv = b->camsv;
  m->seninf = b->rx.top;
  if (r1_dma_open(&b->dma, &b->m4u, m) || r1_irq_open(&b->irq, r) ||
      r1_power_on(&b->power, &s)) {
    finish(b, 0);
    return -1;
  }
  return 0;
}
static int sensor(void *ctx, uint8_t addr, const uint8_t *tx, unsigned n,
                  uint8_t *rx, unsigned us) {
  Board *b = ctx;
  return r1_cam_i2c2(&b->bus, addr, tx, n, rx, us);
}
static int receiver(void *ctx) {
  Board *b = ctx;
  b->receiver_result = r1_receiver_start(&b->rx);
  return b->receiver_result;
}
static int wait_irq(void *ctx, uint32_t mask, unsigned ms, uint32_t *bits) {
  Board *b = ctx;
  return r1_irq_wait(&b->irq, mask, ms, bits);
}
static int irq_fence(void *ctx) {
  Board *b = ctx;
  return r1_irq_before_reset(&b->irq);
}
static int sync_cpu(void *ctx) {
  Board *b = ctx;
  return r1_irq_fence(&b->irq) || r1_dma_sync(&b->dma);
}
#if defined(R1_CAMERA_BOARD) || defined(R1_BOARD_SWIVEL_MODEL)
static int camera_allowed(Board *b) {
  struct r1_thermal current={0};
  const struct r1_thermal *sample=b->temperatures;
  if (b->sample_thermal) {
    if (b->sample_thermal(b->thermal_ctx,&current)) return 0;
    sample=&current;
  }
  return b->monotonic_ms && r1_limits(sample,b->monotonic_ms()).camera_allowed;
}
#endif
enum r1_cam_result r1_board_capture(Board *b, uint32_t *out, size_t count) {
  if (!b || !out || count < R1_WIDTH * R1_HEIGHT) return R1_CAM_INVALID;
  if (b->quarantined) return R1_CAM_QUARANTINED;
  if (b->used) return R1_CAM_BUSY;
#if defined(R1_CAMERA_BOARD) || defined(R1_BOARD_SWIVEL_MODEL)
  if (!b->motor || (b->facing!=0 && b->facing!=180) || !camera_allowed(b))
    return R1_CAM_DISABLED;
  b->used=1;
  if (b->initial_io) {
    /* The two-second settling interval outlives a thermal sample.
     * Never move a pre-referenced lens through the home stop again. */
    if (b->motor->known || !b->sample_thermal ||
        r1_motor_bind(b->motor,b->initial_io,b->route.tree,b->route.tree_bytes))
      return R1_CAM_DISABLED;
    if (swivel_home(b->motor)) {
      b->quarantined=1;
      return R1_CAM_QUARANTINED;
    }
    if (!camera_allowed(b)) return R1_CAM_DISABLED;
  }
  if (b->motor->known!=1) return R1_CAM_DISABLED;
  if (swivel(b->motor,b->facing)) {
    b->quarantined=1;
    return R1_CAM_QUARANTINED;
  }
  /* The turn takes hundreds of milliseconds. Check the temperature again
   * before powering the sensor, and park on a clean refusal. */
  if (!camera_allowed(b)) {
    if (swivel(b->motor,90)) b->quarantined=1;
    return b->quarantined ? R1_CAM_QUARANTINED : R1_CAM_DISABLED;
  }
#endif
  b->used = 1;
  struct r1_cam_owner owner = {b, claim, sensor, receiver, delay, wait_irq, irq_fence, sync_cpu, finish};
  enum r1_cam_result result = r1_capture(&owner, out, count);
#if defined(R1_CAMERA_BOARD) || defined(R1_BOARD_SWIVEL_MODEL)
  if (!b->quarantined && swivel(b->motor,90)) b->quarantined=1;
#endif
  /* Preview conversion precedes teardown and parking. A late failure
   * invalidates the converted pixels just as it invalidates the lease. */
  if (b->quarantined && result==R1_CAM_OK)
    for (size_t i=0;i<R1_WIDTH*R1_HEIGHT;i++) out[i]=0;
  return b->quarantined ? R1_CAM_QUARANTINED : result;
}
#endif
