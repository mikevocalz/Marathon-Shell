#ifndef R1_CAMERA_POWER_H
#define R1_CAMERA_POWER_H
#include <stddef.h>
#include <stdint.h>

enum r1_power_result {
  R1_POWER_OK, R1_POWER_DISABLED, R1_POWER_INVALID, R1_POWER_BUSY,
  R1_POWER_WIRING, R1_POWER_PINS, R1_POWER_SERVICE, R1_POWER_DELAY,
  R1_POWER_QUARANTINED
};

/* Resolve phandles against the actual merged tree. The first two are
 * regulator providers identified by name, the last three cam0 supplies.
 * Never request an analog voltage from the aliased digital regulator. */
struct r1_power_rails {
  uint32_t vcamio, vcamd, cam0_vcamio, cam0_vcamd, cam0_vcama;
};

/* Optional libfdt adapter. Reads cam0 supplies and validates their providers. */
enum r1_power_result r1_power_rails_fdt(struct r1_power_rails *out,
                                        const void *tree, size_t bytes);

/* One serialized board worker holds exclusive camera ownership throughout.
 * Before on: admit battery/temperature, finish swivel motion, reserve the
 * domain, GPIO page and supplies, prepare inactive pins and check pad slew.
 * gpio points at device-mapped 0x10005000. Keep it and ctx valid until off.
 *
 * tg0 controls the 24 MHz source including r1_receiver_prepare on enable.
 * rail takes a provider phandle and microvolts. Both acquire a verified
 * vote on enable and release only this owner's vote on disable. Never
 * disable a shared/default-on regulator blindly. Return zero on success,
 * positive for a rejected acquire with no effect, negative if uncertain.
 * No late work after return. Honor timeout_us on both paths.
 * delay_us waits at least the requested interval, bounded by the owner.
 * No callback may reenter the sequencer or release the camera lease. */
struct r1_power_owner {
  void *ctx;
  volatile uint32_t *gpio;
  size_t gpio_bytes;
  struct r1_power_rails rails;
  int (*tg0)(void *, unsigned hz, int enable, unsigned timeout_us);
  int (*rail)(void *, uint32_t provider, unsigned uv, int enable,
              unsigned timeout_us);
  int (*delay_us)(void *, unsigned);
};

/* Zero initialize once. Private while live. Do not copy or reset on error.
 * Call on inside claim. On failure the completed prefix is unwound unless
 * quarantined. Call off only after DMA idle, stream off and receiver teardown.
 * On capture quarantine skip off. On either quarantine retain resources
 * and exclusion for explicit board recovery. */
struct r1_camera_power {
  struct r1_power_owner owner;
  unsigned depth;
  int quarantined;
};
enum r1_power_result r1_power_on(struct r1_camera_power *,
                                 const struct r1_power_owner *);
enum r1_power_result r1_power_off(struct r1_camera_power *);
#endif
