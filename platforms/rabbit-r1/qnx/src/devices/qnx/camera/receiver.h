#ifndef R1_RECEIVER_H
#define R1_RECEIVER_H
#include <stddef.h>
#include <stdint.h>

enum {
  R1_RX_TOP_PA = 0x1a040000, R1_RX_TOP_BYTES = 0x8000,
  R1_RX_ANALOG_PA = 0x11c10000, R1_RX_ANALOG_BYTES = 0x6000
};
enum r1_rx_result {
  R1_RX_OK, R1_RX_DISABLED, R1_RX_ARGUMENT, R1_RX_TRIM, R1_RX_STATE,
  R1_RX_BUSY, R1_RX_DELAY, R1_RX_CAL_A, R1_RX_CAL_B, R1_RX_VERIFY,
  R1_RX_QUARANTINE
};
struct r1_rx_trim { uint32_t a, b; };
/* Optional libfdt adapter. Only the two factory words leave the parser. */
int r1_receiver_trim_fdt(struct r1_rx_trim *out, const void *tree, size_t bytes);

/* One zero-initialized object per exclusive power cycle. The board owner
 * supplies the two Device mappings, trim and bounded microsecond delay.
 * Keep the object and mappings stable through stop. Serialize all calls. */
struct r1_receiver {
  volatile uint32_t *top, *analog;
  size_t top_bytes, analog_bytes;
  uint64_t top_phys, analog_phys;
  struct r1_rx_trim trim;
  void *ctx;
  int (*delay_us)(void *, unsigned);
  unsigned phase; /* private */
};

/* After the owner enables MCLK, before sensor power-on. */
int r1_receiver_prepare(struct r1_receiver *rx);
/* For r1_cam_owner.receiver, in sensor standby after HI846 init. */
int r1_receiver_start(void *rx);
/* After CAMSV stops and sensor enters standby, before rail/clock removal.
 * On quarantine retain exclusive ownership until board recovery. */
int r1_receiver_stop(struct r1_receiver *rx);
#endif
