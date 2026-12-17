#ifndef R1_GADGET_H
#define R1_GADGET_H
/* The model owns no board handles. Time is monotonic milliseconds. */
#include <stdint.h>
#include "calculator.h"
#include "notes.h"

enum gadget_view {
  SYSTEM, APPS, SETTINGS, POWER_SETTINGS, WIFI, ABOUT, NOTES, EDIT, DELETE_NOTE,
  CALC, STOPWATCH, TIMER
};
struct gadget {
  enum gadget_view view;
  int focus, pressed, finger, x, y, tracking, cancelled;
  int reverse, diagnostics, idle_mode, idle, from_apps;
  uint64_t activity, watch_start, elapsed, lap, remaining, finish;
  int running, minutes, ringing;
  struct r1_calculator calculator;
  struct r1_notes notes;
  int loaded, note, shift, symbols, cursor, dirty, save_failed;
};
static inline uint64_t watch_time(const struct gadget *g, uint64_t now) {
  return g->elapsed + (g->running && now >= g->watch_start ? now - g->watch_start : 0);
}
static inline int gadget_tick(struct gadget *g, uint64_t now, int activity) {
  static const unsigned delay[] = {60000, 15000, 30000, 120000, 0};
  if (activity || !g->activity || now < g->activity) g->activity = now;
  int change = 0;
  if (g->finish && now >= g->finish) {
    g->ringing = 1;
    g->finish = 0;
    change = 1;
  }
  int idle = !g->ringing && delay[g->idle_mode] &&
             now - g->activity >= delay[g->idle_mode];
  change |= idle != g->idle;
  g->idle = idle;
  return change;
}
static inline void gadget_open(struct gadget *g, enum gadget_view view) {
  g->view = view;
  g->focus = view == ABOUT || view == WIFI || view == DELETE_NOTE ? 0 :
             view == TIMER ? 3 : 1;
  g->shift = g->symbols = 0;
  if (view == TIMER && !g->minutes) g->minutes = 5;
}
static inline int gadget_count(const struct gadget *g) {
  switch (g->view) {
    case APPS: return 6;
    case SETTINGS: return 5;
    case POWER_SETTINGS: return 2;
    case NOTES: return g->notes.count + (g->notes.count < 6);
    case EDIT: return 38;
    case DELETE_NOTE: return 1;
    case CALC: return 18;
    case STOPWATCH: return 2;
    case TIMER: return 4;
    default: return 0;
  }
}
struct gadget_rect { int x, y, w, h; };
static inline int inside(struct gadget_rect b, int x, int y) {
  return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
}
/* All touch rectangles and rendered controls share these coordinates.
 * The bootloader occupies the strip between the two groups. */
static inline struct gadget_rect gadget_box(enum gadget_view view, int i) {
  if (!i) return (struct gadget_rect){16, 9, 104, 58};
  int j = i - 1;
  switch (view) {
    case SYSTEM: return (struct gadget_rect){i == 1 ? 24 : 157, 8, i == 1 ? 123 : 163, 60};
    case APPS:
      return (struct gadget_rect){20 + j%2*224, j < 4 ? 84 + j/2*102 : 416, 214, 91};
    case NOTES: case SETTINGS:
      return (struct gadget_rect){20, j < 3 ? 82+j*70 : 412+(j-3)*63, 440, j < 3 ? 62 : 56};
    case POWER_SETTINGS:
      return (struct gadget_rect){20, 418 + j*86, 440, 74};
    case EDIT:
      if (i >= 36) return (struct gadget_rect){20+(i-36)*148, 243, 140, 50};
      if (i == 35) return (struct gadget_rect){356, 9, 108, 58};
      if (i >= 31) return (struct gadget_rect){10 + (i-31)*116, 560, 112, 49};
      return (struct gadget_rect){10+j%10*46, 410+j/10*50, 43, 46};
    case CALC:
      if (i>16) return (struct gadget_rect){18 + (i-17)*224, 540, 218, 59};
      return (struct gadget_rect){18 + j%4*112, j<8 ? 145+j/4*72 : 410+(j/4-2)*65,
                                  106, j<8 ? 65 : 59};
    case DELETE_NOTE: return (struct gadget_rect){20, 464, 440, 80};
    default:
      return (struct gadget_rect){20 + j%2*224, 420+j/2*88, 214, 76};
  }
}
static inline int gadget_hit(const struct gadget *g, int x, int y) {
  int home = g->view == SYSTEM;
  int count = home ? 2 : gadget_count(g);
  for (int i = home; i <= count; ++i) {
    if (g->view == TIMER && (g->finish || g->ringing) && (i==1 || i==2)) continue;
    struct gadget_rect b = gadget_box(g->view,i);
    /* Give each key the space up to the next key, including the gutter. */
    if (g->view == EDIT && i >= 1 && i <= 30) {
      b.w = 46;
      b.h = 50;
    }
    if (inside(b,x,y)) return i;
  }
  return -1;
}
static inline char note_char(const struct gadget *g, int i) {
  static const char letters[] = "qwertyuiopasdfghjkl.zxcvbnm,?!";
  static const char symbols[] = "1234567890@#$%&*-+=/():;'\"_!?~";
  _Static_assert(sizeof letters == 31 && sizeof symbols == 31, "keyboard layout");
  char c = g->symbols ? symbols[i-1] : letters[i-1];
  return g->shift && c >= 'a' && c <= 'z' ? (char)(c-'a'+'A') : c;
}
static inline char calc_char(int i) {
  return "C<*/789-456+123=0."[i-1];
}
#endif
