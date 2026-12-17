#ifndef R1_GADGET_INPUT_H
#define R1_GADGET_INPUT_H
#include "navigation.h"
#include "sidekey.h"
#ifndef R1_NOTES_PATH
#define R1_NOTES_PATH "/dev/shmem/r1-notes"
#endif

static inline void notes_flush(struct gadget *g) {
  if (!g->dirty) return;
  g->save_failed = r1_notes_save(&g->notes, R1_NOTES_PATH) != 0;
  g->dirty = g->save_failed;
}

static inline enum r1_nav_action gadget_select(struct r1_nav *n, int i, uint64_t ms) {
  struct gadget *g = &n->apps;
  if (i == 0) {
    enum gadget_view dest = APPS;
    switch (g->view) {
      case APPS: dest = SYSTEM; break;
      case SETTINGS: dest = g->from_apps ? APPS : SYSTEM; break;
      case POWER_SETTINGS: case WIFI: case ABOUT: dest = SETTINGS; break;
      case EDIT: notes_flush(g); dest = NOTES; break;
      case DELETE_NOTE: dest = EDIT; break;
      default: break;
    }
    gadget_open(g, dest);
    return R1_NONE;
  }
  switch (g->view) {
    case SYSTEM:
      g->from_apps = i == 1;
      gadget_open(g, i == 1 ? APPS : SETTINGS);
      break;
    case APPS: {
      static const enum gadget_view apps[] = {NOTES, CALC, STOPWATCH, TIMER, SETTINGS, SYSTEM};
      gadget_open(g, apps[i-1]);
      if (g->view == NOTES && !g->loaded) {
        g->loaded = r1_notes_load(&g->notes, R1_NOTES_PATH) ? -1 : 1;
      }
      if (g->view == SYSTEM) r1_activate_tab(n, R1_PROCESSES);
      break;
    }
    case SETTINGS:
      if (i == 1) gadget_open(g, POWER_SETTINGS);
      if (i == 2) gadget_open(g, WIFI);
      if (i == 3) g->reverse ^= 1;
      if (i == 4) g->diagnostics ^= 1;
      if (i == 5) gadget_open(g, ABOUT);
      break;
    case POWER_SETTINGS:
      if (i == 1) g->idle_mode = (g->idle_mode + 1) % 5;
      if (i == 2) return R1_POWER;
      break;
    case NOTES:
      if (g->loaded < 0) break;
      g->note = i - 1;
      if (g->note == g->notes.count) {
        g->note = r1_note_new(&g->notes);
        if (g->note < 0) break;
        g->dirty = 1;
      }
      g->cursor = (int)strlen(g->notes.text[g->note]);
      gadget_open(g, EDIT);
      break;
    case EDIT:
      if (i == 35) gadget_open(g, DELETE_NOTE);
      else if (i == 31) g->symbols ^= 1;
      else if (i == 32) g->shift ^= 1;
      else {
        char *s = g->notes.text[g->note];
        int len = (int)strlen(s);
        if (i == 36 || i == 37) {
          g->cursor = r1_limit(g->cursor + (i == 36 ? -1 : 1),len);
          break;
        }
        if (i == 34) {
          if (!g->cursor) break;
          memmove(s+g->cursor-1,s+g->cursor,(size_t)(len-g->cursor+1));
          --g->cursor;
        } else {
          if (len >= R1_NOTE_CHARS) break;
          char key = i == 33 ? ' ' : i == 38 ? '\n' : note_char(g,i);
          memmove(s+g->cursor+1,s+g->cursor,(size_t)(len-g->cursor+1));
          s[g->cursor++] = key;
        }
        g->dirty = 1;
        g->shift = 0;
      }
      break;
    case DELETE_NOTE:
      r1_note_delete(&g->notes,g->note);
      g->dirty = 1;
      notes_flush(g);
      gadget_open(g, NOTES);
      break;
    case CALC: r1_calculate(&g->calculator,calc_char(i)); break;
    case STOPWATCH:
      if (i == 1) {
        g->elapsed = watch_time(g,ms);
        g->watch_start = ms;
        g->running ^= 1;
      } else if (g->running) g->lap = watch_time(g,ms);
      else g->lap = g->elapsed = 0;
      break;
    case TIMER:
      if (i == 4 || g->ringing) {
        g->finish = g->remaining = g->ringing = 0;
      } else if (i == 3) {
        if (g->finish) {
          g->remaining = g->finish > ms ? g->finish - ms : 0;
          g->finish = 0;
        } else {
          g->finish = ms + (g->remaining ? g->remaining : 60000u * g->minutes);
          g->remaining = 0;
        }
      } else if (!g->finish) {
        g->remaining = 0;
        if (i == 1 && g->minutes > 1) --g->minutes;
        if (i == 2 && g->minutes < 99) ++g->minutes;
      }
      break;
    default: break;
  }
  if (g->focus > gadget_count(g)) g->focus = 0;
  return R1_NONE;
}

/* Capture a complete contact before dispatch. Never pass an app release
 * to the controls behind it. A held key always reaches the Power menu. */
static inline int gadget_input(struct r1_nav *n, uint64_t ms, int status,
    const struct r1_touch *sample, int steps, int key, enum r1_nav_action *action) {
  struct gadget *g = &n->apps;
  const struct r1_point *p = sample->points;
  int hit = status > 0 && sample->count ? gadget_hit(g,p->x,p->y) : -1;
  if (!g->view && !g->tracking && (hit < 0 || !p->active || n->down ||
                                   n->blocked || n->awaiting_lift)) return 0;
  /* A cancelled power gesture cannot press an app control underneath it.
   * Recover the wheel and key even if the panel never sends a release. */
  if (status < 0 || (g->tracking && ms - n->last_touch > 350) ||
      (status > 0 && sample->count > 1)) {
    g->tracking = g->cancelled = 0;
    n->blocked = 1;
  }
  if (status > 0) n->last_touch = ms;
  if (n->blocked || n->awaiting_lift) {
    if (status > 0 && (!sample->count || (sample->count == 1 && !p->active)))
      n->blocked = n->awaiting_lift = 0;
    status = 0;
  }
  if (key == R1_KEY_HOLD) {
    if (g->tracking || (status>0 && sample->count)) {
      g->tracking = g->cancelled = 0;
      n->blocked = 1;
    }
    notes_flush(g);
    *action = R1_POWER;
    return 1;
  }
  if (status > 0 && sample->count && p->active) {
    if (!g->tracking) {
      g->tracking = 1;
      g->x = p->x; g->y = p->y; g->finger = (int)p->id;
      g->pressed = hit;
    }
    if ((int)p->id != g->finger || hit != g->pressed ||
        abs(g->x - (int)p->x)>12 || abs(g->y - (int)p->y)>12) g->cancelled = 1;
  } else if (status > 0 && g->tracking) {
    int valid = !g->cancelled && g->pressed >= 0 && (!sample->count ||
       ((int)p->id == g->finger && hit == g->pressed &&
        abs(g->x - (int)p->x)<=12 && abs(g->y - (int)p->y)<=12));
    g->tracking = g->cancelled = 0;
    if (valid) {
      g->focus = g->pressed;
      *action = gadget_select(n,g->pressed,ms);
    }
  } else if (!g->tracking && steps) {
    g->focus = r1_limit((int64_t)g->focus + steps, gadget_count(g));
    if (g->view == TIMER && (g->finish || g->ringing) &&
        (g->focus == 1 || g->focus == 2)) g->focus = steps < 0 ? 0 : 3;
  } else if (!g->tracking && key == R1_KEY_BRIEF && g->view != SYSTEM) {
    /* The degraded key source can back out, never activate a selection. */
    *action = gadget_select(n,0,ms);
  } else if (!g->tracking && key == R1_KEY_CLICK) {
    *action = gadget_select(n,g->focus,ms);
  }
  return 1;
}
#endif
