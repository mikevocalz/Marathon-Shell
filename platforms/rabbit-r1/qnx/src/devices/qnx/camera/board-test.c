/* Link the board adapter, real IRQ and DMA state machines and the capture
 * register model. Replace services outside this boundary with test doubles. */
#include "board.h"
#ifdef R1_BOARD_SWIVEL_MODEL
#include "motor.h"
#include "motor-gpio.h"
#include "../power/thermal.h"
#endif
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static enum { NORMAL, NO_TRIM, BEFORE_RESET, AFTER_RESET, RETIRED, LOST_DMA, TEARDOWN, STALE, FIRST_SHOT, STALE_HOME, FAILED_HOME, LOST_LEASE, NO_REFRESH, FAILED_PARK } fault;
static uint32_t c[1024], s[8192], pol[8], gic[1024], out[R1_WIDTH * R1_HEIGHT];
static uint8_t data[R1_CAM_DMA];
static int attached, mapped, freed, powered, reset, read_after_vsync, stopped;
#define C(o) c[(o)/4]
#define S(o) s[(o)/4]
uint32_t r1_model_read(volatile uint32_t *r, unsigned o) {
  assert(r == s || (r == c && o != 0x1c));
  return r[o/4];
}
void r1_model_write(volatile uint32_t *r, unsigned o, uint32_t v) {
  if (r == s) { assert(o == 0x4a14); S(o) = 0; return; }
  assert(r == c && attached && powered);
  C(o) = v;
  if (o == 0x20 && v == 1) {
    if (++reset == 2) assert(read_after_vsync);
    C(o) = 3;
  }
  if (o == 0x2c) ++C(0x114);
}
uint32_t r1_irq_read(volatile const uint32_t *r, unsigned o) {
  if (r == c && o == 0x1c) {
    uint32_t v = C(o);
    C(o) = 0;
    if (stopped && !C(0x18)) {
      ++read_after_vsync;
      if ((fault == BEFORE_RESET && reset == 1) || (fault == AFTER_RESET && reset == 2))
        v |= 0x10000;
    }
    return v;
  }
  return r[o/4];
}
int r1_irq_attach(unsigned v) { assert(v == 275 && !attached++); return 2; }
int r1_irq_detach(int id) { assert(id == 2 && attached--); return 0; }
uint64_t r1_irq_now(void) { return 1000; }
int r1_irq_block(int masked, uint64_t deadline) {
  assert(masked && attached && deadline > 1000);
  if (C(0x504) & 1) {
    C(0x1c) = R1_IRQ_DONE;
    --C(0x114);
  } else {
    C(0x1c) = R1_IRQ_VSYNC;
    stopped = 1;
  }
  return 0;
}
void *r1_model_alloc(void) { return data; }
int r1_model_resolve(void *p, uint64_t *pa, size_t *n) {
  assert(p == data); *pa = 0x81000000; *n = sizeof data; return 0;
}
int r1_model_free(void *p) { assert(p == data && !mapped && !freed++); return 0; }
static int map(void *p, uint64_t pa, size_t n, uint64_t *io) {
  assert(!p && pa == 0x81000000 && n == sizeof data && !mapped++);
  *io = 0x48000000; return 0;
}
static int fence(void *p, uint64_t io, size_t n) {
  assert(!p && io == 0x48000000 && n == sizeof data && mapped);
  if (powered) assert(reset == 2 && read_after_vsync == 2);
  memset(data, 255, sizeof data);
  return fault == LOST_DMA;
}
static int unmap(void *p, uint64_t io, size_t n) {
  assert(!p && io == 0x48000000 && n == sizeof data && mapped--);
  return 0;
}
int r1_irq_verify_fdt(const void *t, size_t n) { return !t || !n; }
int r1_receiver_trim_fdt(struct r1_rx_trim *v, const void *t, size_t n) {
  assert(v && t && n); return fault == NO_TRIM ? R1_RX_TRIM : 0;
}
enum r1_power_result r1_power_rails_fdt(struct r1_power_rails *v, const void *t, size_t n) {
  assert(v && t && n); return R1_POWER_OK;
}
int r1_receiver_prepare(struct r1_receiver *r) { assert(r && attached); return 0; }
int r1_receiver_stop(struct r1_receiver *r) { assert(r); return 0; }
int r1_receiver_start(void *r) { assert(r && powered); return 0; }
enum r1_power_result r1_power_on(struct r1_camera_power *p, const struct r1_power_owner *o) {
  assert(!powered++ && !o->tg0(o->ctx, 24000000, 1, 20000));
  p->owner = *o;
  return R1_POWER_OK;
}
enum r1_power_result r1_power_off(struct r1_camera_power *p) {
  assert(!attached && powered && !p->owner.tg0(p->owner.ctx, 24000000, 0, 20000));
  powered = 0;
  return fault == TEARDOWN ? R1_POWER_QUARANTINED : R1_POWER_OK;
}
int r1_cam_i2c2(void *p, uint8_t a, const uint8_t *tx, unsigned n, uint8_t *rx, unsigned us) {
  assert(powered && a == 0x20 && n && us);
  if (fault == RETIRED) { ((struct r1_cam_bus *)p)->retired = 1; return -1; }
  if (rx) *rx = tx[1] == 0x17 ? 8 : 0x46;
  return 0;
}
static int delay(void *p, unsigned us) {
  assert(!p && us);
  S(0x4a14) = 0x9044; S(0x2d14) = (1632u << 16) | 1224;
  return 0;
}
static int clock_vote(void *p, unsigned hz, int on, unsigned us) {
  assert(!p && hz == 24000000 && (on == 0 || on == 1) && us); return 0;
}
static int rail(void *p, uint32_t id, unsigned uv, int on, unsigned us) {
  (void)p; (void)id; (void)uv; (void)on; (void)us; return 0;
}
static int ready(void *p) { (void)p; return 1; }
static uint64_t now(void *p) { (void)p; return 1; }
#ifdef R1_BOARD_SWIVEL_MODEL
static unsigned steps, checks;
static int safe_move(void *ctx) {(void)ctx;return !powered;}
static int motor_pin(void *ctx,enum motor_pin pin,int high) {
  (void)ctx;assert(!powered);
  if(pin==STEP && high) {
    ++steps;
    if((steps==12 && fault==FAILED_HOME) || (steps==2161 && fault==FAILED_PARK)) return -1;
  }
  return 0;
}
static int motor_wait(void *ctx,unsigned us){(void)ctx;assert(!powered && us);return 0;}
static uint64_t check_time(void) {
  ++checks;
  return (fault==STALE && checks==2) || (fault>=FIRST_SHOT && checks>=2) ? 3000 : 100;
}
static int sample(void *ctx,struct r1_thermal *t) {
  assert(ctx==&checks && !powered);
  return r1_temperature(t,checks && fault!=STALE_HOME?2990:10,23000,34000,55000);
}
int r1_motor_bind(struct motor *m,struct r1_swivel_io *io,const void *tree,size_t n) {
  assert(!m->known && io && tree==data && n==1 && !powered);
  if(fault==LOST_LEASE) return -1;
  *m=(struct motor){NULL,safe_move,motor_pin,motor_wait,0,0};
  return 0;
}
#endif
int main(int argc, char **argv) {
  assert(argc == 2);
  fault = atoi(argv[1]);
  assert(fault<=FAILED_PARK);
  pol[7] = 1u << 19;
  C(0x53c) = 0x100; C(0x10) = 0x40000000; C(0x20) = 2;
  struct r1_camera_board b = {
    .supply = {.tg0=clock_vote,.rail=rail,.delay_us=delay},
    .bus = {.base=data,.physical=R1_CAM_I2C2_BASE,.bytes=4096,.ready=ready,.now_us=now},
    .m4u = {NULL,map,fence,unmap},
    .route = {.tree=data,.tree_bytes=1,.vector=275,.camsv_phys=R1_CAMSV0,
      .camsv=c,.sysirq=pol,.gicd=gic,.camsv_bytes=sizeof c,.sysirq_bytes=sizeof pol,.gicd_bytes=sizeof gic},
    .camsv=c, .rx={.top=s}
  };
#ifdef R1_BOARD_SWIVEL_MODEL
  struct motor lens={NULL,safe_move,motor_pin,motor_wait,90,1};
  struct r1_thermal thermal={0};
  assert(!r1_temperature(&thermal,10,23000,34000,55000));
  struct r1_swivel_io io={0};
  if(fault>=FIRST_SHOT) {
    lens=(struct motor){0}; b.initial_io=&io;
    if(fault!=NO_REFRESH) b.sample_thermal=sample;
    b.thermal_ctx=&checks;
  }
  b.motor=&lens;b.facing=fault%2?0:180;b.temperatures=&thermal;b.monotonic_ms=check_time;
#endif
  enum r1_cam_result result = r1_board_capture(&b, out, R1_WIDTH * R1_HEIGHT);
#ifdef R1_BOARD_SWIVEL_MODEL
  if(fault>=FIRST_SHOT) {
      assert(b.used && !powered && !mapped);
      if(fault==FIRST_SHOT) {
          assert(result==R1_CAM_OK && steps==2700 && checks==3 && lens.angle==90);
          assert(out[0]==UINT32_MAX && !b.quarantined);
      } else if(fault==FAILED_PARK) {
          assert(result==R1_CAM_QUARANTINED && b.quarantined && !lens.known && steps==2161);
          assert(read_after_vsync==2);
          for(size_t i=0;i<R1_WIDTH*R1_HEIGHT;i++) assert(!out[i]);
      } else if(fault==FAILED_HOME) {
          assert(result==R1_CAM_QUARANTINED && b.quarantined && !lens.known && steps==12);
      } else {
          assert(result==R1_CAM_DISABLED && !b.quarantined);
          assert(fault==STALE_HOME ? steps==1620 && lens.angle==90 : !steps);
      }
      unsigned before=steps;
      assert(r1_board_capture(&b,out,R1_WIDTH*R1_HEIGHT)!=R1_CAM_OK && before==steps);
      return 0;
  }
  if(fault==STALE) {
      assert(result==R1_CAM_DISABLED && !powered && !mapped && lens.angle==90 && steps==1080);
      return 0;
  }
  if(!b.quarantined) assert(lens.angle==90 && steps==1080 && !powered);
  else assert(steps==540);
#endif
  const enum r1_cam_result expected[] = {R1_CAM_OK,R1_CAM_BUSY,R1_CAM_IRQ,R1_CAM_SYNC,
      R1_CAM_QUARANTINED,R1_CAM_QUARANTINED,R1_CAM_QUARANTINED};
  assert(result == expected[fault]);
  if (fault == NORMAL) assert(out[0] == UINT32_MAX && read_after_vsync == 2);
  if (fault <= AFTER_RESET) assert(!mapped && !attached && !powered && !b.quarantined);
  else assert(b.quarantined && !freed && mapped);
  assert(r1_board_capture(&b, out, R1_WIDTH * R1_HEIGHT) != R1_CAM_OK);
}
