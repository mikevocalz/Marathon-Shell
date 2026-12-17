#ifndef R1_KEY_NAVIGATION_H
#define R1_KEY_NAVIGATION_H
#include "sidekey.h"
#include "navigation.h"

static inline void r1_board_wheel(struct r1_nav *n, int steps, int off_available) {
  if (!steps || n->down) return;
  if (n->dialog == R1_CHOOSE || n->dialog == R1_VERIFY)
    n->wheel_menu = 1;
  if (n->dialog == R1_CHOOSE) {
    /* Follow visual order, stopping at either end. */
    if (steps < 0)
      n->focus = (!n->focus || n->focus == R1_CANCEL) && off_available
                     ? R1_OFF : R1_REBOOT;
    else
      n->focus = n->focus == R1_REBOOT && off_available ? R1_OFF : R1_CANCEL;
  } else if (n->dialog == R1_VERIFY) {
    n->focus = steps < 0 ? R1_ACCEPT : R1_CANCEL;
  } else if (!n->dialog) {
    r1_wheel(n, steps);
  }
}

static inline enum r1_nav_action r1_key_navigation(struct r1_nav *n,
    enum r1_key_event key, int off_available) {
  if (n->dialog == R1_DELAY && key != R1_KEY_IDLE)
    return R1_CANCEL;
  if (key == R1_KEY_FAULT)
    return n->focus != R1_NONE ? R1_CANCEL : R1_NONE;
  if (key != R1_KEY_CLICK && key != R1_KEY_HOLD) return R1_NONE;
  /* Back remains available even if touch is stuck. r1_menu blocks
   * the outstanding contact until release when closing the dialog. */
  if (n->dialog == R1_FAILED) return R1_CANCEL;
  if (n->down) {
    if (n->dialog || key != R1_KEY_CLICK) return R1_NONE;
    r1_interrupt(n);
  }
  if (!n->dialog) {
    if (key == R1_KEY_HOLD) return R1_POWER;
    r1_activate_tab(n, r1_tab_focus(n));
    return R1_NONE;
  }
  /* Retain button-only recovery until the wheel moves in this menu. */
  if (!n->wheel_menu && key == R1_KEY_CLICK) {
    if (n->dialog == R1_CHOOSE) {
      if (!n->focus || n->focus == R1_CANCEL)
        n->focus = off_available ? R1_OFF : R1_REBOOT;
      else n->focus = n->focus == R1_OFF ? R1_REBOOT : R1_CANCEL;
    } else if (n->dialog == R1_VERIFY) {
      n->focus = n->focus == R1_ACCEPT ? R1_CANCEL : R1_ACCEPT;
    } else return R1_CANCEL;
    return R1_NONE;
  }
  if (n->dialog == R1_CHOOSE &&
      (n->focus == R1_REBOOT || (off_available && n->focus == R1_OFF)))
    return n->focus;
  /* A confirmation requires a separate hold or a positioned tap. */
  if (n->dialog == R1_VERIFY && n->focus == R1_ACCEPT)
    return key == R1_KEY_HOLD ? R1_ACCEPT : R1_NONE;
  return R1_CANCEL;
}
#endif
