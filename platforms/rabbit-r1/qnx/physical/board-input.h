/* RAM-only System client. The GPIO fallback is exclusively for recovery.
 * A contact without a position never selects a page or a power action. */
#include "key-navigation.h"
#ifdef R1_USB_CONSOLE
#include "usb-console.h"
#endif
#ifdef R1_GADGET_APPS
#include "gadget-input.h"
#endif
#include "contact.h"
#include "restart.h"
#ifdef R1_GADGET_APPS
#include "../panel.h"
#endif
static struct restart_input emergency;
static struct contact contact;
static int key_fault;
static unsigned recovered_buttons, cancelled_touches;
static void emergency_prompt(void) {
  const char *s[] = {"", "Wait for the prompt", "Tap twice to restart",
                     "Tap once more", "Tap to cancel restart", "Restart requested"};
  word(26, 149, 31, 0xf7f6ed, "Restart R1?");
  word(26, 228, 28, 0xff6236, s[emergency.state]);
}
#if defined(R1_INPUT_TEST) && (defined(R1_PHYSICAL) || defined(R1_VM_FIXTURE))
#error Test input must run in isolation
#endif
#if defined(R1_PHYSICAL) || defined(R1_INPUT_TEST)
#include "sensors.h"
static int board_sample(uint64_t ms, struct r1_touch *sample,
                        int *steps, int *key, int *tap) {
#ifdef R1_INPUT_TEST
  *tap = contact_sample(&contact, ms, !(r1_test_read(0x10005000, 0x200) & 1));
#else
  static volatile const uint32_t *gpio;
  if (!gpio)
    gpio = mmap_device_memory(NULL, 4096, PROT_READ | PROT_NOCACHE, 0, 0x10005000);
  if (gpio && gpio != MAP_FAILED)
    *tap = contact_sample(&contact, ms, !(gpio[0x200 / 4] & 1));
#endif
  static uint64_t last_key;
  if (ms < last_key || ms - last_key >= 10) {
    *key = r1_key_event(ms);
    key_fault = *key == R1_KEY_FAULT;
    last_key = ms;
  }
  return r1_sensors(ms, sample, steps);
}
#elif defined(R1_VM_FIXTURE)
#ifdef R1_GADGET_FIXTURE
#include "gadget-fixture.h"
#else
#include "board-fixture.h"
#endif
#else
#error Select a board input source
#endif

static void power_failed(struct r1_nav *n, enum r1_nav_action request) {
  n->requested = request;
  n->dialog = R1_FAILED;
  n->focus = R1_NONE;
  n->wheel_menu = 0;
  n->deadline = 0;
}

static int poll_buttons(struct r1_nav *n, uint64_t ms) {
  if (emergency.state == R1_REQUEST) return 0;
#ifdef R1_USB_CONSOLE
  if (n->dialog != R1_USB_WAIT) r1_console_tick(ms);
#endif
  static int positioned;
  int steps = 0, key = 0, tap = 0;
  struct r1_touch sample = {0};
  int status = board_sample(ms, &sample, &steps, &key, &tap);
#ifdef R1_USB_RESTART_ARMED
  enum r1_link prior_usb = usb_status;
  int checking = n->dialog == R1_USB_WAIT && n->requested == R1_NONE;
  int empty_report = status > 0 && !sample.count && !n->down && !n->blocked;
  int usb_cancel = (status && !(checking && empty_report)) ||
                   steps || key || tap || contact.active;
#endif
  int page = n->page, first = n->first, down = n->down, drag = n->drag;
  int wheel_menu = n->wheel_menu, selected = n->selected;
  enum r1_dialog dialog = n->dialog;
  enum r1_nav_action focus = n->focus;
  enum restart_state old = emergency.state;
  enum r1_nav_action action = R1_NONE;
  static int suppress_key, held;
  if (key == R1_KEY_DOWN) {
    held = 1;
    suppress_key = dialog == R1_DELAY;
  }
#ifdef R1_GADGET_APPS
  /* A CST328 up report and the recovery GPIO pulse are not fresh input. */
  int activity = (status > 0 && sample.count == 1 && sample.points[0].active) ||
                 steps || dialog ||
                 (key && key != R1_KEY_FAULT);
  int changed = gadget_tick(&n->apps, ms, activity);
  if (!dialog && suppress_key &&
      (key == R1_KEY_CLICK || key == R1_KEY_HOLD || key == R1_KEY_BRIEF)) {
    key = R1_KEY_IDLE;
    held = suppress_key = 0;
  }
  static uint64_t last_contact;
  static int tx,ty,tid,interrupted;
  if(key==R1_KEY_HOLD && mb){
    queue_cmd(4,0,0);
    last_contact=0;
  }
  if(!dialog && emergency.state==R1_NORMAL && key!=R1_KEY_HOLD){
    /* A menu may close on a stationary Cancel before the finger lifts.
     * Retire that gesture only on a genuine lift, even in the Qt app. */
    if ((n->awaiting_lift || n->blocked) && status > 0 &&
        (!sample.count || (sample.count == 1 && !sample.points[0].active))) {
      (void)r1_touch_report(n, &sample, ms - n->last_touch);
      return changed;
    }
    if(!active(ms))return changed;
    if(__atomic_exchange_n(&mb->showPower,0,__ATOMIC_ACQ_REL)){
      r1_menu(n,R1_POWER,ms,r1_can_poweroff());
      return 1;
    }
    const struct r1_point *p=sample.points;
    int lifted=status>0 && (!sample.count || (sample.count==1 && !p->active));
    // Two queue slots must remain available for the last move and release.
    // Under load, cancel an entire contact instead of stranding a held key.
    int pressure = READ(mb->writer)-READ(mb->reader) >= 62;
    if(interrupted || (pressure && (last_contact || (status>0 && !lifted))) ||
       sample.count>1 || (status<0 && last_contact) ||
       (last_contact && status>0 && sample.count && (int)p->id!=tid)){
      // A second finger or bad read cannot finish a key or start another
      // one in the middle of the same gesture. Wait for a clean lift.
      if(last_contact)queue_cmd(4,0,0);
      last_contact=0;
      interrupted=!lifted;
    }else if(status>0 && !lifted){
      int x=(int)p->x,y=(int)p->y;
      if(!last_contact || abs(tx-x)>10 || abs(ty-y)>10){
        queue_cmd(1,x,y); tx=x;ty=y;tid=(int)p->id;
      }
      last_contact=ms;
    }else if(last_contact && (lifted || ms-last_contact>145)){
      // A one-finger up packet can carry the final displacement. The
      // empty packet has no coordinates and must retain the last point.
      if(lifted && sample.count && ((int)p->x!=tx || (int)p->y!=ty))
        queue_cmd(1,(int)p->x,(int)p->y);
      last_contact=0;
      queue_cmd(2,0,0);
    }
    if(steps && !pressure)queue_cmd(3,steps>0?1:-1,0);
    if(key==R1_KEY_CLICK || key==R1_KEY_BRIEF){held=0;if(!pressure)queue_cmd(3,0,0);}
    return changed;
  }
  if (!dialog && emergency.state == R1_NORMAL &&
      gadget_input(n,ms,status,&sample,steps,key,&action)) {
    if (key != R1_KEY_IDLE && key != R1_KEY_DOWN) held = 0;
    if (sample.count) positioned = 1;
    if (action == R1_POWER) r1_menu(n,action,ms,r1_can_poweroff());
    return changed || status > 0 || steps || action || key == R1_KEY_CLICK || key == R1_KEY_BRIEF;
  }
  if (!dialog && n->apps.reverse && steps)
    steps = steps == INT32_MIN ? INT32_MAX : -steps;
#endif
  uint64_t quiet = ms - n->last_touch;
  unsigned limit = dialog == R1_VERIFY ? 300 : 1000;
  /* A bad panel read is not Back. Drop an unfocused contact
   * and wait for a real lift. A fault with a key selection, a confirmation
   * press, a USB request or a countdown must still abort the operation. */
  if (status < 0 && !n->focus && (dialog == R1_CHOOSE || (dialog == R1_VERIFY && !n->down))) {
    n->down = n->drag = 0;
    n->blocked = 1;
    n->target = n->focus = R1_NONE;
    ++cancelled_touches;
  } else if (status < 0 || (n->down && quiet > limit)) {
    r1_interrupt(n);
    if (status >= 0) {
      ++cancelled_touches;
      n->blocked = 0;
    }
  }
  if (status > 0) {
    n->last_touch = ms;
    if (sample.count) {
      positioned = 1;
      emergency = (struct restart_input){0};
    }
    action = r1_touch_report(n, &sample, quiet);
    if (!down && n->down) {
      n->press_ms = ms;
      /* Let a choice begun before the idle deadline finish. Never
       * extend the confirmation, USB or shutdown timers. */
      if (n->dialog == R1_CHOOSE && ms < n->deadline &&
          (n->target == R1_REBOOT || n->target == R1_OFF))
        n->deadline = ms + R1_CHOICE_IDLE_MS;
    }
  }
  /* A lift can act immediately. Bound the wait for reversible actions
   * from the first sample, even if the panel keeps reporting a hold. */
  if (n->down && !action && !key && !steps && !tap &&
      ms - n->press_ms >= 40 && ms - n->press_ms <= 300) {
    action = r1_stationary_button(n);
    if (action) ++recovered_buttons;
  }
  if (!dialog && emergency.state != R1_REQUEST &&
      (steps || key == R1_KEY_CLICK || key == R1_KEY_BRIEF)) {
    emergency = (struct restart_input){0};
    tap = 0;
  }
  if (!positioned && !dialog) {
    if (r1_restart_input(&emergency, ms, tap) == R1_REQUEST &&
        old != R1_REQUEST) {
      n->power_error = r1_request_restart();
      if (n->power_error) {
        emergency = (struct restart_input){0};
        power_failed(n, R1_REBOOT);
      }
    }
  }
  /* Do not lose a wheel step to a stale list contact. */
  int stale_row = steps && !status && down && page && !dialog &&
                  n->target == R1_NONE && quiet >= 300;
  if (stale_row) n->down = 0;
  /* A completed list touch and a wheel step can share a poll. Do not
   * use the pre-release state to throw away that step. */
  int list_ready = page && !dialog && !n->down && !n->blocked;
  if (steps && !action && (list_ready || (status <= 0 && !down)) &&
      emergency.state == R1_NORMAL) {
    if (dialog && held) suppress_key = 1;
    r1_board_wheel(n, steps, r1_can_poweroff());
  }
  if (key == R1_KEY_CLICK || key == R1_KEY_BRIEF || key == R1_KEY_HOLD ||
      key == R1_KEY_FAULT) held = 0;
  if (dialog == R1_DELAY && (tap || steps)) action = R1_CANCEL;
  /* A brief press can page or dismiss an error, never confirm power. */
  if (key == R1_KEY_BRIEF)
    key = !dialog || dialog == R1_FAILED ? R1_KEY_CLICK : R1_KEY_IDLE;
  if (suppress_key && (key == R1_KEY_HOLD || key == R1_KEY_CLICK)) {
    key = R1_KEY_IDLE;
    suppress_key = 0;
  }
  if (key && !(steps && dialog && key != R1_KEY_FAULT) && !action &&
      emergency.state == R1_NORMAL && n->dialog == dialog)
    action = r1_key_navigation(n, key, r1_can_poweroff());
#ifdef R1_USB_RESTART_ARMED
  if (dialog == R1_USB_WAIT) {
    if (usb_cancel || n->dialog != dialog || ms >= n->deadline) {
      action = R1_CANCEL;
    } else if (usb_status == LINK_OFF || usb_status >= LINK_WAIT) {
      usb_status = r1_usb_poll(n->requested == R1_REBOOT);
      if (usb_status == LINK_REQUEST && n->requested != R1_REBOOT) {
        action = R1_CANCEL;
      } else if (usb_status == LINK_REQUEST) {
        n->dialog = R1_VERIFY;
        action = R1_ACCEPT;
      }
    }
    if (action == R1_ACCEPT || action == R1_CANCEL) {
      r1_usb_close();
      usb_status = LINK_OFF;
    }
  }
#endif
  if (dialog || action == R1_POWER) {
    enum r1_nav_action request = r1_menu(n, action, ms, r1_can_poweroff());
    /* A press that closes a dialog belongs to the dialog through release. */
    if (dialog && n->dialog != dialog && held) suppress_key = 1;
    /* Consume only the confirming IRQ. New GPIO taps still cancel. */
    if (n->dialog != dialog && (n->dialog == R1_DELAY || n->dialog == R1_USB_WAIT))
      contact.active = 0;
    if (request == R1_REBOOT || request == R1_OFF) {
      n->power_error = request == R1_REBOOT ? r1_request_restart() : r1_request_poweroff();
      if (n->power_error) {
        power_failed(n, request);
      } else {
        emergency.state = R1_REQUEST;
      }
    }
  }
  /* Keep sampling a button through its initial down instead of spending
   * the next poll drawing a transient state and missing a short lift. */
  int redraw_touch = down != n->down && (!n->down || !n->target);
#ifdef R1_GADGET_APPS
  if (changed) return 1;
#endif
#ifdef R1_USB_RESTART_ARMED
  if (usb_status != prior_usb) return 1;
#endif
  return selected != n->selected || redraw_touch || drag != n->drag || wheel_menu != n->wheel_menu ||
         focus != n->focus || page != n->page || first != n->first || dialog != n->dialog ||
         old != emergency.state;
}

static int buttons(struct r1_nav *n) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
  return poll_buttons(n, (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}
