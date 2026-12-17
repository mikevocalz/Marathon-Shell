#ifndef R1_SCREEN_BATTERY_H
#define R1_SCREEN_BATTERY_H
#include <stdint.h>

/* Zero initialize once per exclusive WACS2 worker. Single-threaded. */
struct r1_battery {
  uint64_t poll_ms, charger_ms, code_ms, changed_since_ms;
  unsigned code;
  int chrdet, mv;
  unsigned started, next_adc, charger_valid, retired;
};

/* Sampling policy in milliseconds. Two alternating reads per second.
 * Age is measured from the earlier of the two voltage observations. */
enum { R1_BATTERY_INTERVAL = 500, R1_BATTERY_EXPIRY = 2500 };

static inline int r1_battery_recent(uint64_t now, uint64_t then) {
  return now >= then && now - then < R1_BATTERY_EXPIRY;
}

/* MT6357 RGS_CHRDET only. No inference about MT6370 charging or USB. */
static inline int r1_battery_charger(const struct r1_battery *b, uint64_t ms) {
  if (!b || b->retired || !b->charger_valid || ms < b->poll_ms ||
      !r1_battery_recent(ms, b->charger_ms)) return -1;
  return b->chrdet;
}

/* Last demonstrably changed LBAT reading in mV. Unknown is -1. */
static inline int r1_battery_mv(const struct r1_battery *b, uint64_t ms) {
  if (!b || b->retired || !b->mv || ms < b->poll_ms ||
      !r1_battery_recent(ms, b->changed_since_ms)) return -1;
  return b->mv;
}

/* Call only after the worker has verified SWCID and completed TOPSTATUS.
 * The callback is sidekey.c's existing bounded read_pmic. One attempt at
 * most. Propagate -1 into the shared worker's permanent stopped latch.
 * -2 means no command submitted. Zero includes skipped and invalid samples. */
static inline int r1_battery_poll(struct r1_battery *b, uint64_t ms,
                                  int (*read_pmic)(unsigned)) {
  if (!b || b->retired) return -1;
  if (!read_pmic) {
    b->retired = 1;
    return -1;
  }
  if (b->started) {
    if (ms < b->poll_ms) {
      b->charger_valid = b->code = b->next_adc = 0;
      b->mv = 0;
      b->poll_ms = ms;
      return 0;
    }
    if (ms - b->poll_ms < R1_BATTERY_INTERVAL) return 0;
  }
  b->started = 1;
  b->poll_ms = ms;
  /* MT6357_CHR_TOP_CON0 and MT6357_AUXADC_ADC14, byte offsets. */
  int value = read_pmic(b->next_adc ? 0x10a2u : 0x0a88u);
  if (value < 0) {
    b->charger_valid = b->code = 0;
    b->mv = 0;
    if (value == -2) return -2;
    b->retired = 1;
    return -1;
  }
  unsigned word = (unsigned)value;
  if (!b->next_adc) {
    b->next_adc = 1;
    b->charger_valid = word < 0xffffu;
    b->chrdet = (int)((word >> 4) & 1u);
    b->charger_ms = ms;
    return 0;
  }
  b->next_adc = 0;
  unsigned code = word & 0xfffu;
  /* READY alone can be left over from boot. Reject saturation and require
   * two consecutive ready observations with different conversion codes. */
  if (word >= 0xffffu || !(word & 0x8000u) || !code || code == 0xfffu) {
    b->code = 0;
    b->mv = 0;
    return 0;
  }
  if (!b->code || !r1_battery_recent(ms, b->code_ms)) {
    b->mv = 0;
  } else if (code != b->code) {
    /* Rabbit lbat_read_volt, 12 bits, 1800 mV reference, DT ratio 3/1. */
    b->mv = (int)((code * 1800u * 3u) >> 12);
    b->changed_since_ms = b->code_ms;
  }
  b->code = code;
  b->code_ms = ms;
  return 0;
}
#endif
