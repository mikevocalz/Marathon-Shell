#ifndef R1_NAVIGATION_H
#define R1_NAVIGATION_H
#include "input.h"
#include <stdint.h>
#include <stdlib.h>

enum r1_nav_action {
  R1_NONE, R1_OVERVIEW, R1_PROCESSES, R1_POWER, R1_REBOOT, R1_OFF,
  R1_CANCEL, R1_ACCEPT, R1_ARM_USB, R1_CHECK_USB
};
enum r1_dialog { R1_CLOSED, R1_CHOOSE, R1_VERIFY, R1_DELAY, R1_FAILED, R1_USB_WAIT };
#ifdef R1_GADGET_APPS
#include "gadget.h"
#endif
struct r1_nav {
#ifdef R1_GADGET_APPS
  struct gadget apps;
#endif
  int page, first, selected, rows, wheel_menu;
  int down, blocked, drag, id, x, y, origin, origin_first;
  enum r1_nav_action target, requested, focus;
  enum r1_dialog dialog;
  uint64_t deadline;
  int awaiting_lift, power_error;
  uint64_t last_touch, press_ms;
};
enum { R1_VISIBLE = 5, R1_ROW = 49, R1_CHOICE_IDLE_MS = 15000 };

/* Keep selection distinct from the first row on screen. The middle
 * of the physical panel is occupied by the bootloader overlay. */
static inline int r1_row_y(int slot) {
  return slot < 3 ? 159 + R1_ROW * slot : 420 + R1_ROW * (slot - 3);
}
static inline int r1_visible_end(const struct r1_nav *n) {
  if (n->rows <= 0) return 0;
  return n->rows - n->first > R1_VISIBLE ? n->first + R1_VISIBLE : n->rows;
}
static inline int r1_limit(int64_t value, int end) {
  return value < 0 ? 0 : value > end ? end : (int)value;
}
static inline void r1_scroll(struct r1_nav *n, int64_t row) {
  if (!n->page || n->dialog) return;
  n->selected = r1_limit(row, n->rows > 0 ? n->rows - 1 : 0);
  n->first = r1_limit(n->first, n->rows > R1_VISIBLE ? n->rows - R1_VISIBLE : 0);
  if (n->selected < n->first) n->first = n->selected;
  if (n->selected - n->first >= R1_VISIBLE)
    n->first = n->selected - R1_VISIBLE + 1;
}
static inline int r1_row_at(const struct r1_nav *n, int x, int y) {
  if (!n->page || n->dialog || x < 16 || x >= 464) return -1;
  for (int i = n->first; i < r1_visible_end(n); ++i) {
    int top = r1_row_y(i - n->first) - 29;
    if (y >= top && y < top + 40) return i;
  }
  return -1;
}
static inline void r1_wheel(struct r1_nav *n, int steps) {
  if (!steps || n->down || !n->page || n->dialog) return;
  /* Keep the selected process in its slot while there are more rows
   * to reveal. At a page boundary only the highlight moves. */
  int next = r1_limit((int64_t)n->selected + steps, n->rows > 0 ? n->rows - 1 : 0);
  n->first = r1_limit((int64_t)n->first + next - n->selected,
                      n->rows > R1_VISIBLE ? n->rows - R1_VISIBLE : 0);
  r1_scroll(n, next);
}
/* A click and a tap use the same tab action. Scrolling is independent. */
static inline void r1_activate_tab(struct r1_nav *n, enum r1_nav_action a) {
  if (!n->dialog && (a == R1_OVERVIEW || a == R1_PROCESSES)) {
    n->page = a == R1_PROCESSES;
    if (!n->page) n->selected = n->first = 0;
  }
}
static inline enum r1_nav_action r1_tab_focus(const struct r1_nav *n) {
  return n->page ? R1_OVERVIEW : R1_PROCESSES;
}
static inline enum r1_nav_action r1_hit(enum r1_dialog dialog, int x, int y) {
  if (x < 24 || x >= 456 || y < 0 || y >= 640)
    return R1_NONE;
  if (dialog) {
    if (y >= 510 && y < 584)
      return R1_CANCEL;
    if (dialog == R1_CHOOSE && y >= 171 && y < 249) {
      if (x < 232) return R1_REBOOT;
      if (x >= 248) return R1_OFF;
    }
#ifdef R1_USB_RESTART_ARMED
    if (dialog == R1_CHOOSE && y >= 330 && y < 394)
      return R1_CHECK_USB;
    if (dialog == R1_VERIFY && y >= 259 && y < 310)
      return R1_ARM_USB;
#endif
    return dialog == R1_VERIFY && y >= 400 && y < 478 ? R1_ACCEPT : R1_NONE;
  }
#ifdef R1_RAM_POWEROFF
  if (x >= 338 && y >= 8 && y < 68)
    return R1_POWER;
#endif
  if (y >= 510 && y < 584) {
    if (x < 232) return R1_OVERVIEW;
    if (x >= 248) return R1_PROCESSES;
  }
  return R1_NONE;
}
static inline void r1_interrupt(struct r1_nav *n) {
  n->down = 0;
  n->blocked = 1;
  /* A sensor fault cancels a pending action, never its error report. */
  if (n->dialog == R1_FAILED) return;
  n->focus = n->requested = R1_NONE;
  n->dialog = R1_CLOSED;
}
/* A stationary press can navigate even when the panel drops its last
 * packet. Never manufacture a lift. Power choices only open a dialog.
 * A real lift must separate this gesture from any privileged tap. */
static inline enum r1_nav_action r1_stationary_button(struct r1_nav *n) {
  if (!n->down || n->drag || n->blocked) return R1_NONE;
  switch (n->target) {
    case R1_PROCESSES: case R1_OVERVIEW: case R1_POWER:
    case R1_REBOOT: case R1_OFF: case R1_CANCEL:
      n->down = 0;
      n->awaiting_lift = 1;
      r1_activate_tab(n, n->target);
      return n->target;
    default:
      return R1_NONE;
  }
}
/* The first Power choice only shows confirmation. Allow a little finger
 * movement within that large button. Crossing the target boundary still
 * cancels, and accepting the operation always keeps the 12 px limit. */
static inline int r1_touch_slop(const struct r1_nav *n) {
  if (n->dialog == R1_CHOOSE &&
      (n->target == R1_REBOOT || n->target == R1_OFF)) return 28;
  return 12;
}
/* A complete, single-contact press and release must hit the same control.
 * A drag remains a drag even if it returns to its starting point. */
static inline enum r1_nav_action r1_touch_report(struct r1_nav *n,
    const struct r1_touch *sample, uint64_t quiet) {
  if (!sample || sample->count > 1) {
    r1_interrupt(n);
    return R1_NONE;
  }
  const struct r1_point *p = sample->points;
  if (sample->count && (p->x >= 480 || p->y >= 640 ||
                        ((n->down || n->awaiting_lift) && p->id != (unsigned)n->id))) {
    r1_interrupt(n);
    return R1_NONE;
  }
  if (!sample->count || !p->active) {
    n->awaiting_lift = 0;
    enum r1_nav_action a = n->down && !n->drag && !n->blocked ? n->target : R1_NONE;
    if (sample->count && (r1_hit(n->dialog, p->x, p->y) != a ||
        abs((int)p->x - n->x) > r1_touch_slop(n) ||
        abs((int)p->y - n->y) > r1_touch_slop(n)))
      a = R1_NONE;
    if (n->down && !n->drag && !n->blocked && n->target == R1_NONE) {
      int row = r1_row_at(n, n->x, n->y);
      if (row >= 0 && (!sample->count ||
          (row == r1_row_at(n, p->x, p->y) && abs((int)p->x - n->x) <= 12 &&
           abs((int)p->y - n->y) <= 12))) n->selected = row;
    }
    n->down = n->blocked = 0;
    r1_activate_tab(n, a);
    return a;
  }
  /* Latch cancellation on contact, even if the release packet is lost. */
  if (n->dialog == R1_DELAY) {
    r1_interrupt(n);
    return R1_NONE;
  }
  if (n->blocked) return R1_NONE;
  int x = p->x, y = p->y;
  enum r1_nav_action hit = r1_hit(n->dialog, x, y);
  if (!n->down) {
    /* A stream of motion cannot press through to another control.
     * Even a long gap cannot authorize a power choice or confirmation.
     * Process countdown cancellation and real lifts before this guard. */
    if (n->awaiting_lift &&
        (quiet < 100 || hit == R1_REBOOT || hit == R1_OFF ||
         hit == R1_ACCEPT || hit == R1_ARM_USB ||
         (abs(x - n->x) <= 12 && abs(y - n->y) <= 12)))
      return R1_NONE;
    n->down = 1;
    n->drag = 0;
    n->id = (int)p->id;
    n->x = x;
    n->y = y;
    n->origin = n->selected;
    n->origin_first = n->first;
    n->target = hit;
  } else {
    int dy = n->y - y;
    if (hit != n->target || abs(x - n->x) > r1_touch_slop(n) ||
        abs(dy) > r1_touch_slop(n))
      n->drag = 1;
    if (n->drag && n->page && !n->dialog && n->y >= 80 && n->y < 510) {
      int delta = (dy + (dy < 0 ? -R1_ROW / 2 : R1_ROW / 2)) / R1_ROW;
      n->first = r1_limit((int64_t)n->origin_first + delta,
                          n->rows > R1_VISIBLE ? n->rows - R1_VISIBLE : 0);
      r1_scroll(n, (int64_t)n->origin + delta);
    }
  }
  return R1_NONE;
}

/* Screen input has no timed recovery. */
static inline enum r1_nav_action r1_touch_event(struct r1_nav *n,
    const struct r1_touch *sample) {
  return r1_touch_report(n, sample, 0);
}

/* Only a second, spatially separate button arms the cancellable request. */
static inline enum r1_nav_action r1_menu(struct r1_nav *n, enum r1_nav_action a,
                                     uint64_t ms, int available) {
  if (a == R1_CANCEL || (n->dialog && n->dialog != R1_FAILED && ms >= n->deadline)) {
    enum r1_nav_action result = R1_NONE;
    if (a != R1_CANCEL && n->dialog == R1_DELAY && !n->down &&
        (!n->blocked || n->focus == R1_ACCEPT) && ms - n->deadline < 500 &&
        (n->requested == R1_REBOOT || (n->requested == R1_OFF && available)))
      result = n->requested;
    n->focus = n->requested = R1_NONE;
    n->dialog = R1_CLOSED;
    if (n->down) r1_interrupt(n);
    return result;
  }
  if (!n->dialog && a == R1_POWER) {
    n->focus = R1_NONE;
    n->wheel_menu = 0;
    n->dialog = R1_CHOOSE;
    n->deadline = ms + R1_CHOICE_IDLE_MS;
  } else if (n->dialog == R1_CHOOSE && (a == R1_REBOOT || (a == R1_OFF && available))) {
    n->requested = a;
    n->focus = R1_NONE;
    n->dialog = R1_VERIFY;
    n->deadline = ms + 10000;
#ifdef R1_USB_RESTART_ARMED
  } else if (n->dialog == R1_CHOOSE && a == R1_CHECK_USB &&
             !n->down && !n->blocked && !n->awaiting_lift) {
    n->requested = n->focus = R1_NONE;
    n->dialog = R1_USB_WAIT;
    n->deadline = ms + 60000;
  } else if (n->dialog == R1_VERIFY && n->requested == R1_REBOOT &&
             a == R1_ARM_USB && !n->down && !n->blocked) {
    n->dialog = R1_USB_WAIT;
    n->focus = R1_NONE;
    n->deadline = ms + 300000;
#endif
  } else if (n->dialog == R1_VERIFY && a == R1_ACCEPT) {
    n->dialog = R1_DELAY;
    n->deadline = ms + 3500;
  }
  return R1_NONE;
}
#endif
