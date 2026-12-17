/* Host integration test. Only MMIO, clock, rendering and system requests
 * are replaced. Both drivers run through the board's actual polling loop. */
#if !defined(R1_INPUT_TEST) || !defined(R1_SIDEKEY_TEST) || !defined(R1_SENSOR_TEST)
#error Requires isolated test backends
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

static uint64_t now;
static unsigned down, contact_low, command, busy, restarts;
#ifdef R1_USB_RESTART_ARMED
#include "input.h"
static int injected, wheel_step;
static struct r1_touch panel_event;
static int fixture_panel(uint64_t ms, struct r1_touch *t, int *steps);
#include "sensors.h"
#define r1_sensors fixture_panel
#include "usb-restart.h"
static enum r1_link usb_status, model_link;
static int closed;
static int permit;
enum r1_link r1_usb_poll(int allow_restart) { permit=allow_restart; return model_link; }
void r1_usb_close(void) { ++closed; }
#endif
static int test_clock(int id, struct timespec *ts) {
  assert(id == CLOCK_MONOTONIC);
  ts->tv_sec = now / 1000;
  ts->tv_nsec = now % 1000 * 1000000;
  return 0;
}

static int r1_can_poweroff(void) { return 1; }
static int restart_error;
static int r1_request_restart(void) { ++restarts; return restart_error; }
static unsigned shutdowns;
static int shutdown_error;
static int r1_request_poweroff(void) {
  assert(shutdown_error && !shutdowns);
  ++shutdowns;
  return shutdown_error;
}
static void word(int x, int y, int size, unsigned color, const char *s) {
  (void)x; (void)y; (void)size; (void)color; (void)s;
}
#define clock_gettime test_clock
#include "board-input.h"
#undef clock_gettime
#ifdef R1_USB_RESTART_ARMED
#undef r1_sensors
static int fixture_panel(uint64_t ms, struct r1_touch *t, int *steps) {
  if (wheel_step) {
    *steps = wheel_step;
    wheel_step = 0;
    if (!injected) return 0;
  }
  if (!injected) return r1_sensors(ms,t,steps);
  if (injected < 0) { injected = 0; return -1; }
  injected=0;
  *t=panel_event;
  return 1;
}
#endif

/* PMIC replies immediately unless the bus is already busy. */
static int matrix = 0xffff;
int keypad(void) { return matrix; }
int connect_wrapper(void) { return 1; }
uint32_t load_reg(unsigned offset) {
  if (offset == 0x9c || offset == 0xa0)
    return 1;
  assert(offset == 0xc24);
  if (busy) return 0x00420000;
  if (!command) return 0x00400000;
  return 0x00460000 | (command == 0x50000 ? 0x5710 : down ? 8 : 10);
}
void store_reg(unsigned offset, uint32_t value) {
  if (offset == 0xc20) {
    assert(!busy && !command && (value == 0x50000 || value == 0x120000));
    command = value;
  } else {
    assert(offset == 0xc28 && value == 1 && command);
    command = 0;
  }
}

/* Both I2C channels gated. GPIO contact still reaches the board. */
uint32_t r1_test_read(uint32_t base, unsigned offset) {
  if (base == 0x10005000 && (offset == 0x220 || offset == 0x20 || offset == 0x3b0))
    return 0;
  if (base == 0x10005000 && offset == 0x200) return !contact_low;
  if (base == 0x10000000 && offset == 0xa0) return 0;
  assert(base == 0x10001000 && offset == 0x90);
  return 1 << 11;
}
void r1_test_write(uint32_t base, unsigned offset, uint16_t value) {
  (void)base; (void)offset; (void)value;
  assert(0 && "unexpected I2C write");
}
uint64_t r1_test_us(void) { return now * 1000; }

static struct r1_nav nav = {.rows = 12};
static void run(unsigned duration) {
  for (unsigned i = 0; i < duration; i += 10) {
    now += 10;
    buttons(&nav);
    assert(!command);
  }
}
static void press(unsigned duration) {
  down = 1;
  run(duration);
  down = 0;
  run(150);
}

#if defined(R1_GADGET_APPS) && defined(R1_USB_RESTART_ARMED)
static void send_point(int x, int y) {
  panel_event = (struct r1_touch){.count=x>=0, .points={{x,y,1,1,1}}};
  injected=1;
  run(10);
}
static void select_control(int index) {
  struct gadget_rect b=gadget_box(nav.apps.view,index);
  send_point(b.x+b.w/2,b.y+b.h/2);
  send_point(-1,0);
}
static void app_checks(void) {
  nav=(struct r1_nav){0};
  struct gadget *g=&nav.apps;
  select_control(1);
  assert(g->view==APPS);
  wheel_step=1;
  run(10);
  press(120);
  assert(g->view==CALC);
  select_control(5);
  select_control(12);
  select_control(14);
  select_control(16);
  assert(!strcmp(r1_calc_display(&g->calculator),"9"));
  select_control(0);
  g->loaded=1; /* No access to a device store from the UI fixture. */
  select_control(1);
  select_control(1);
  assert(g->view==EDIT);
  assert(gadget_hit(g,331,481)==17 && gadget_hit(g,375,430)==8);
  select_control(16);
  select_control(8);
  select_control(36);
  select_control(38);
  assert(!strcmp(g->notes.text[0],"h\ni"));
  select_control(34);
  assert(!strcmp(g->notes.text[0],"hi"));
  select_control(35);
  assert(g->view==DELETE_NOTE && !g->focus);
  g->dirty=0;
  nav.dialog=R1_CHOOSE;
  nav.deadline=now+5000;
  send_point(220,523);
  run(100);
  assert(!nav.dialog && nav.awaiting_lift);
  send_point(220,523);
  send_point(-1,0);
  assert(g->view==DELETE_NOTE && g->notes.count==1);
  g->focus=1;
  nav.dialog=R1_DELAY;
  nav.requested=R1_REBOOT;
  nav.deadline=now+3000;
  press(120);
  assert(!nav.dialog && !restarts && g->notes.count==1);
  nav.dialog=R1_USB_WAIT;
  nav.deadline=now+5000;
  press(120);
  assert(closed==1 && !nav.dialog && !restarts && g->notes.count==1);
  closed=0;
  enum r1_nav_action action=R1_NONE;
  struct r1_touch empty={0};
  assert(gadget_input(&nav,now,0,&empty,0,R1_KEY_BRIEF,&action));
  assert(!action && g->view==EDIT && g->notes.count==1);
  select_control(35);
  g->focus=1;
  send_point(222,510);
  run(410);
  assert(!g->tracking && nav.blocked);
  wheel_step=-1;
  run(10);
  assert(!g->focus);
  press(1300);
  assert(nav.dialog==R1_CHOOSE && !restarts);
  send_point(-1,0);
  send_point(220,540);
  send_point(-1,0);
  assert(!nav.dialog && g->notes.count==1);
  select_control(0);
  assert(g->view==EDIT);
  select_control(0);
  select_control(0);
  select_control(3);
  select_control(1);
  run(500);
  select_control(2);
  assert(g->lap>=500 && g->running);
  select_control(1);
  assert(!g->running && g->elapsed>=g->lap);
  select_control(0);
  select_control(4);
  select_control(3);
  assert(g->finish==now+300000);
  assert(!gadget_hit(g,45,30) && gadget_hit(g,55,435)==-1);
  g->finish=now+20;
  select_control(0);
  assert(g->ringing && g->view==APPS);
  select_control(4);
  select_control(3);
  assert(!g->ringing && !g->finish);
  select_control(0);
  select_control(5);
  select_control(1);
  select_control(1);
  assert(g->idle_mode==1);
  run(15020);
  assert(g->idle);
  select_control(0);
  assert(!g->idle && g->view==SETTINGS);
  select_control(3);
  select_control(0);
  select_control(6);
  assert(nav.page && !g->view && g->reverse);
  nav.rows=7;
  wheel_step=-1;
  run(10);
  assert(nav.selected==1 && nav.page);
  nav=(struct r1_nav){0};
  puts("R1 app input, timer, idle, note and power cancellation passed");
}
#endif
int main(void) {
  (void)emergency_prompt;
  run(200);
  contact_low = 1;
  run(100);
  contact_low = 0;
  run(200);
  assert(!nav.page && nav.blocked && !nav.dialog);
  press(40);
  assert(nav.page && !nav.first);
  struct r1_key_stats stats = r1_key_stats();
  assert(stats.level && stats.presses == 1 && stats.clicks == 1 &&
         !stats.faults && stats.max_gap == 10);
  press(120);
  assert(!nav.page && !nav.first);
  nav.page = 1;
  nav.first = R1_VISIBLE;
  busy = 1;
  press(120);
  assert(key_fault && nav.first == R1_VISIBLE);
  busy = 0;
  run(650);
  assert(!key_fault && nav.first == R1_VISIBLE);
  press(1300);
  assert(nav.dialog == R1_CHOOSE);
  press(40);
  assert(nav.dialog == R1_CHOOSE && nav.focus != R1_OFF && nav.focus != R1_REBOOT);
  assert(r1_key_stats().faults == 1);
  press(120);
  assert(nav.focus == R1_OFF);
  /* Failed touch cancels a power choice, never confirms it. */
  contact_low = 1;
  run(30);
  assert(!nav.dialog && !nav.requested);
  contact_low = 0;
  run(200);
  down = 1;
  run(30);
  contact_low = 1;
  run(100);
  down = contact_low = 0;
  run(200);
  assert(!nav.page && !nav.first);
  nav.page = 1;
  matrix = 0xfffd;
  run(250);
  matrix = 0xffff;
  run(120);
  assert(!nav.page && r1_key_stats().matrix_presses == 1);
  matrix = 0xfffd;
  run(20);
  press(100);
  matrix = 0xffff;
  run(150);
  assert(nav.page && !nav.first && r1_key_stats().matrix_presses == 2);
  matrix = 0xfffd;
  run(300);
  matrix = 0;
  run(110);
  matrix = 0xffff;
  run(110);
  assert(nav.page && !nav.first && !nav.dialog);
  /* K0402 is a union, not necessarily a single sample. */
  assert(r1_key_stats().seen_single && !r1_key_stats().seen_extra &&
         !r1_key_stats().seen_both);
  matrix = 0xfbff;
  run(100);
  assert(r1_key_stats().seen_extra && !r1_key_stats().seen_both);
  assert(nav.page && !nav.first && !nav.dialog);
  matrix = 0xfbfd;
  run(100);
  assert(r1_key_stats().seen_both);
  matrix = 0xfffd;
  run(100);
  matrix = 0xfbff;
  run(120);
  assert(!nav.page && !nav.first && !nav.dialog);
  nav.page = 1;
  nav.first = R1_VISIBLE;
  /* K0402 S001 on the R1: one long press opens the menu exactly once.
   * Release, select with a click, then hold again to open verification. */
  matrix = 0xfbfd;
  run(1200);
  assert(!nav.dialog);
  run(1600);
  assert(nav.dialog == R1_CHOOSE && !nav.focus && !nav.requested);
  matrix = 0xffff;
  run(150);
  assert(nav.dialog == R1_CHOOSE && !nav.focus);
  matrix = 0xfbfd;
  run(120);
  matrix = 0xffff;
  run(120);
  assert(nav.focus == R1_OFF && nav.dialog == R1_CHOOSE);
  matrix = 0xfbfd;
  run(1300);
  matrix = 0xffff;
  run(120);
  assert(nav.dialog == R1_VERIFY && nav.requested == R1_OFF && !nav.focus);
  matrix = 0xfbfd;
  run(1300);
  matrix = 0xffff;
  run(120);
  assert(!nav.dialog && nav.first == R1_VISIBLE && !restarts);
  /* A PMIC hold must not outlive a restriction from a mixed sample. */
  down = 1;
  matrix = 0xfbfd;
  run(100);
  matrix = 0xffff;
  run(100);
  matrix = 0xfffd;
  run(1100);
  assert(!nav.dialog);
  down = 0;
  matrix = 0xffff;
  run(150);
  assert(!nav.dialog && nav.first == R1_VISIBLE);
  /* PMIC leads the mapped key. Hold starts at the first mapped report
   * when the extra unmapped position is also low. */
  down = 1;
  run(60);
  matrix = 0xfbfd;
  run(1200);
  assert(!nav.dialog);
  run(20);
  assert(nav.dialog == R1_CHOOSE && !nav.focus);
  down = 0;
  matrix = 0xffff;
  run(150);
  press(1300);
  assert(!nav.dialog && !restarts);
  /* Two overlapping short holds must not combine into a power hold. */
  down = 1;
  run(700);
  matrix = 0xfffd;
  run(100);
  down = 0;
  run(700);
  assert(!nav.dialog);
  matrix = 0xffff;
  run(150);
  matrix = 0xfffd;
  run(1250);
  assert(nav.dialog == R1_CHOOSE);
  matrix = 0xffff;
  run(100);
  enum r1_nav_action prior = nav.focus;
  matrix = 0xfbfd;
  run(220);
  matrix = 0xffff;
  run(150);
  assert(nav.dialog == R1_CHOOSE && nav.focus != prior && nav.focus == R1_OFF && !nav.requested);
  nav = (struct r1_nav){.page = 1, .first = 2, .rows = 7};
  busy = 1;
  run(120);
  matrix = 0xfbfd;
  run(120);
  matrix = 0xffff;
  run(120);
  assert(!nav.page && !nav.first && !nav.dialog);
  matrix = 0xfbfd;
  run(1300);
  matrix = 0xffff;
  run(120);
  assert(!nav.page && !nav.dialog);
  matrix = 0xfffd;
  run(100);
  now += 300;
  matrix = 0xffff;
  run(120);
  assert(!nav.page && !nav.dialog);
  matrix = 0xfffd;
  run(100);
  matrix = 0;
  run(50);
  matrix = 0xffff;
  run(150);
  assert(!nav.page && !nav.dialog);
  assert(!restarts);
#ifdef R1_USB_RESTART_ARMED
  busy=0;
  run(800);
  assert(!key_fault);
#ifdef R1_GADGET_APPS
  app_checks();
#endif
  nav = (struct r1_nav){0};
  panel_event = (struct r1_touch){.count=1, .points={{400,40,1,1,1}}};
  injected=1;
  run(10);
  run(350);
  panel_event.count=0;
  injected=1;
  run(10);
  assert(nav.dialog == R1_CHOOSE && !restarts);
  nav = (struct r1_nav){.dialog=R1_VERIFY, .requested=R1_REBOOT,
                        .deadline=now+10000};
  panel_event = (struct r1_touch){.count=1, .points={{120,440,1,1,1}}};
  injected=1;
  run(10);
  run(1200);
  assert(!nav.dialog && !restarts);
  panel_event = (struct r1_touch){.count=1, .points={{350,550,1,1,1}}};
  injected=1;
  run(10);
  panel_event.count=0;
  injected=1;
  run(10);
  assert(nav.page && !nav.dialog && !restarts);
  /* A short tap acts at the lift rather than waiting for a timer. */
  nav = (struct r1_nav){0};
  injected = 1;
  panel_event.count = 1;
  assert(!buttons(&nav) && nav.down && !nav.page);
  now += 18;
  injected = 1;
  panel_event.count = 0;
  assert(buttons(&nav) && nav.page && !nav.down && !nav.awaiting_lift);
  /* A 75 ms press and a one-poll release inside the redraw interval. */
  nav = (struct r1_nav){0};
  for (unsigned i = 0; i < 4; ++i) {
    const unsigned target[][2] = {{341,571}, {164,545}, {400,41}, {120,210}};
    panel_event = (struct r1_touch){.count=1,
        .points={{target[i][0],target[i][1],1,1,1}}};
    injected = 1;
    assert(!buttons(&nav) && nav.down);
    for (int j=0; j<3; ++j) {
      injected = 1;
      now += 10;
      assert(!buttons(&nav) && nav.down);
    }
    now += 10;
    injected = 1;
    assert(buttons(&nav) && !nav.down && nav.awaiting_lift);
    now += 35;
    injected = 1;
    panel_event.count = 0;
    assert(!buttons(&nav) && !nav.down && !nav.awaiting_lift);
    assert(nav.page == (i == 0));
  }
  assert(nav.dialog == R1_VERIFY && nav.requested == R1_REBOOT);
  panel_event = (struct r1_touch){.count=1,.points={{120,440,1,1,1}}};
  injected = 1;
  assert(!buttons(&nav) && nav.down);
  run(80);
  assert(nav.dialog == R1_VERIFY && nav.down);
  now += 10;
  injected = 1;
  panel_event.count = 0;
  assert(buttons(&nav) && nav.dialog == R1_DELAY && !restarts);
  injected = 1;
  panel_event.count = 1;
  run(10);
  assert(!nav.dialog && !restarts);
  /* Motion after activation cannot cascade into the next screen. */
  nav = (struct r1_nav){0};
  panel_event = (struct r1_touch){.count=1,.points={{400,41,1,1,1}}};
  injected = 1;
  run(50);
  assert(nav.dialog == R1_CHOOSE && nav.awaiting_lift);
  panel_event.points[0] = (struct r1_point){120,210,1,1,1};
  for (int i=0; i<20; ++i) {
    injected = 1;
    run(20);
    assert(!nav.down && nav.dialog == R1_CHOOSE);
  }
  for (unsigned x=120; x<=340; x+=220) {
    run(160);
    panel_event.points[0].x = x;
    injected = 1;
    run(70);
    assert(!nav.down && nav.dialog == R1_CHOOSE && nav.awaiting_lift);
  }
  panel_event.count = 0;
  injected = 1;
  run(10);
  assert(!nav.awaiting_lift && nav.dialog == R1_CHOOSE);
  /* A side key can confirm after early navigation. Any touch during
   * countdown must still cancel, even inside the motion filter window. */
  nav = (struct r1_nav){.dialog=R1_DELAY, .requested=R1_REBOOT,
      .deadline=now+20, .awaiting_lift=1, .id=1, .last_touch=now};
  panel_event.count = 1;
  injected = 1;
  run(50);
  assert(!nav.dialog && !restarts);
  /* Lost ups must not strand reversible controls or carry a press into
   * the next screen. No silence may confirm a request or arm USB. */
  nav = (struct r1_nav){.rows=7};
  const unsigned buttons_xy[][2] = {
    {341,571}, {164,545}, {400,41}, {120,210}, {250,540},
    {400,41}, {340,210}, {250,540}
  };
  const enum r1_dialog screens[] = {R1_CLOSED, R1_CLOSED, R1_CHOOSE,
      R1_VERIFY, R1_CLOSED, R1_CHOOSE, R1_VERIFY, R1_CLOSED};
  for (unsigned i=0; i<sizeof screens / sizeof *screens; ++i) {
    panel_event = (struct r1_touch){.count=1,
        .points={{buttons_xy[i][0],buttons_xy[i][1],1,1,1}}};
    injected=1;
    run(600);
    assert(nav.page == (i==0) && nav.dialog==screens[i] && !restarts);
    if (i==2 || i==5) {
      /* The power menu opened before the real lift. */
      panel_event.count=0;
      injected=1;
      run(10);
    }
    if (i==3 || i==6) {
      assert(nav.requested==(i==3 ? R1_REBOOT : R1_OFF));
      /* The original finger slides onto confirm after a long pause. */
      panel_event.points[0]=(struct r1_point){120,440,1,1,1};
      injected=1;
      run(10);
      panel_event.count=0;
      injected=1;
      run(10);
      assert(nav.dialog==R1_VERIFY && !restarts);
    }
  }
  nav=(struct r1_nav){0};
  panel_event=(struct r1_touch){.count=1,.points={{341,571,1,1,1}}};
  injected=1;
  run(30);
  panel_event.points[0].y=450;
  injected=1;
  run(1200);
  assert(!nav.page && !nav.dialog && !restarts);
  nav=(struct r1_nav){.dialog=R1_VERIFY,.requested=R1_REBOOT,.deadline=now+10000};
  panel_event.points[0].y=280;
  injected=1;
  run(1200);
  assert(!nav.dialog && !restarts && !closed);
  /* An unrelated lift cannot re-enable confirmation after recovery. */
  nav=(struct r1_nav){.dialog=R1_CHOOSE,.deadline=now+15000};
  panel_event=(struct r1_touch){.count=1,.points={{120,210,1,1,1}}};
  injected=1;
  run(400);
  assert(nav.awaiting_lift && nav.dialog==R1_VERIFY);
  panel_event.points[0]=(struct r1_point){120,210,1,2,0};
  injected=1;
  run(10);
  assert(nav.awaiting_lift && nav.blocked && !nav.dialog && !restarts);
  panel_event.count=0;
  injected=1;
  run(10);
  assert(!nav.awaiting_lift && !nav.blocked);
  nav=(struct r1_nav){.page=1,.rows=7};
  panel_event=(struct r1_touch){.count=1,.points={{200,160,1,1,1}}};
  injected=1;
  run(350);
  wheel_step=1;
  run(10);
  assert(!nav.down && nav.selected==1 && nav.first==1 && nav.page);
  panel_event=(struct r1_touch){.count=1,.points={{200,160,1,1,1}}};
  injected=1;
  run(10);
  panel_event.count=0;
  injected=1;
  wheel_step=1;
  run(10);
  assert(!nav.down && nav.selected==2 && nav.first==2 && nav.page);
  /* Deliver the same delayed GPIO pulse as the panel confirmation.
   * The sensor channels in this fixture are gated, so feed a separate
   * positioned report through the board_sample test hook. */
  nav = (struct r1_nav){.dialog=R1_VERIFY, .requested=R1_REBOOT,
                        .deadline=now+10000};
  panel_event = (struct r1_touch){.count=1, .points={{120,440,1,1,1}}};
  injected = 1;
  contact_low=1;
  run(10);
  injected=1;
  panel_event.count=contact_low=0;
  run(10);
  run(300);
  assert(nav.dialog==R1_DELAY && !restarts);
  panel_event.count=1;
  injected=1;
  run(10);
  assert(!nav.dialog && !restarts);
  nav = (struct r1_nav){.dialog=R1_DELAY, .requested=R1_REBOOT,
                        .deadline=now+3500};
  contact_low=1;
  run(20);
  contact_low=0;
  run(300);
  assert(!nav.dialog && !restarts);
  /* A rejected shutdown stays readable through an input fault. Back
   * dismisses it without reissuing either system request. */
  nav = (struct r1_nav){.dialog=R1_DELAY, .requested=R1_OFF,
                        .deadline=now+10, .wheel_menu=1};
  shutdown_error=12;
  run(10);
  assert(nav.dialog==R1_FAILED && nav.power_error==12 && shutdowns==1);
  shutdown_error=0;
  run(6000);
  assert(nav.dialog==R1_FAILED && nav.requested==R1_OFF);
  panel_event.count=2;
  injected=1;
  run(10);
  panel_event.count=0;
  injected=1;
  run(10);
  assert(nav.dialog==R1_FAILED && nav.requested==R1_OFF);
  panel_event=(struct r1_touch){.count=1,.points={{220,550,1,1,1}}};
  injected=1;
  run(10);
  panel_event.count=0;
  injected=1;
  run(10);
  assert(!nav.dialog && shutdowns==1 && !restarts);
  /* A failed restart also survives a stuck touch and busy PMIC. Only
   * a deliberate key click dismisses it. Consume the stale contact. */
  nav = (struct r1_nav){.dialog=R1_DELAY, .requested=R1_REBOOT,
                        .deadline=now+10};
  restart_error=1;
  run(10);
  assert(nav.dialog==R1_FAILED && nav.power_error==1 && restarts==1);
  run(6000);
  assert(nav.dialog==R1_FAILED && nav.requested==R1_REBOOT);
  panel_event=(struct r1_touch){.count=1,.points={{350,210,1,1,1}}};
  injected=1;
  run(10);
  assert(nav.down);
  busy=1;
  run(120);
  assert(nav.dialog==R1_FAILED);
  matrix=0xfbfd;
  run(120);
  matrix=0xffff;
  run(150);
  assert(key_fault && !nav.dialog && !nav.down && nav.blocked && !nav.page);
  busy=0;
  panel_event.count=0;
  injected=1;
  run(650);
  assert(!nav.blocked && restarts==1 && shutdowns==1 && !nav.dialog);
  restarts=restart_error=0;
  nav = (struct r1_nav){.dialog=R1_VERIFY, .requested=R1_OFF,
                        .deadline=now+10000};
  r1_menu(&nav,R1_ARM_USB,now,1);
  assert(nav.dialog==R1_VERIFY);
  nav.requested=R1_REBOOT;
  r1_menu(&nav,R1_ARM_USB,now,1);
  assert(nav.dialog==R1_USB_WAIT);
  nav.deadline=now+10;
  model_link=LINK_REQUEST;
  run(10);
  assert(!nav.dialog && closed==1 && !restarts);
  nav = (struct r1_nav){.dialog=R1_USB_WAIT, .requested=R1_REBOOT,
                        .deadline=now+10000};
  model_link=LINK_ROLE;
  run(10);
  model_link=LINK_REQUEST;
  run(10);
  assert(nav.dialog==R1_USB_WAIT && usb_status==LINK_ROLE);
  nav.deadline=now+10;
  run(10);
  assert(!nav.dialog && closed==2);
  nav = (struct r1_nav){.dialog=R1_USB_WAIT, .requested=R1_REBOOT,
                        .deadline=now+10000};
  contact.active=1;
  contact.last_low=now;
  run(10);
  assert(!nav.dialog && closed==3 && !restarts);
  contact.active=0;
  nav = (struct r1_nav){.dialog=R1_USB_WAIT, .requested=R1_REBOOT,
                        .deadline=now+30000};
  run(10);
  assert(nav.dialog==R1_DELAY && closed==4);
  run(3490);
  assert(!restarts);
  run(500);
  assert(restarts==1);
  emergency=(struct restart_input){0};
  nav=(struct r1_nav){.dialog=R1_CHOOSE,.deadline=now+15000};
  model_link=LINK_WAIT;
  panel_event=(struct r1_touch){.count=1,.points={{.x=120,.y=350,.active=1}}};
  injected=1; run(10);
  panel_event.count=0; injected=1; run(10);
  assert(nav.dialog==R1_USB_WAIT && nav.requested==R1_NONE);
  injected=1; run(10);
  assert(nav.dialog==R1_USB_WAIT && !permit && usb_status==LINK_WAIT);
  model_link=LINK_REQUEST; run(10);
  assert(!nav.dialog && closed==5 && restarts==1 && !permit);
#endif
  puts("R1 polling loop passed with gated touch, wheel and busy side key");
  return 0;
}
