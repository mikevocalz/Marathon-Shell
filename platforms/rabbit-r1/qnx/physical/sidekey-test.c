/* Build with sidekey.c -DR1_SIDEKEY_TEST. Run each failure case in a fresh
 * process since the hardware backend latches an uncertain transfer. */
#include "sidekey.h"
#include <assert.h>
#include <string.h>

#ifdef R1_SIDEKEY_PHYSICAL
#error Side key tests must never access a board
#endif

#ifndef R1_SIDEKEY_TEST
int main(void) {
  for (unsigned ms = 0; ms < 3000; ms += 20)
    assert(!r1_sidekey(ms));
}
#else
enum fault { OK, MAP, DISABLED, UNINIT, BUSY, STALE, WRONG_ID, TIMEOUT, BAD_DATA, BETWEEN };
static enum fault fault;
static unsigned cmd, commands, clears, reads, delay, level = 0x0a;

int keypad(void) { return -1; }
int connect_wrapper(void) { return fault != MAP; }

uint32_t load_reg(unsigned offset) {
  assert(++reads < 100000);
  if (offset == 0x9c)
    return fault != DISABLED;
  if (offset == 0xa0)
    return 1;
  assert(offset == 0xc24);
  if (fault == UNINIT)
    return 0;
  if (fault == BUSY || (fault == BETWEEN && commands == 1 && !cmd))
    return 0x00420000;
  if (fault == STALE)
    return 0x00460000;
  if (!cmd) {
    if (delay) {
      --delay;
      return 0x00460000; /* previous ACK still settling */
    }
    return 0x00400000;
  }
  if (delay || (fault == TIMEOUT && cmd == 0x00120000)) {
    if (delay)
      --delay;
    return 0x00440000;
  }
  unsigned data = cmd == 0x00050000 ? (fault == WRONG_ID ? 0x5800 : 0x5710)
                                   : (fault == BAD_DATA ? 0xffff : level);
  return 0x00460000 | data;
}

void store_reg(unsigned offset, uint32_t value) {
  if (offset == 0xc20) {
    /* Allow only SWCID and TOPSTATUS read commands, in that order. */
    assert(!cmd && value == ((commands & 1) ? 0x00120000 : 0x00050000));
    cmd = value;
    delay = 2;
    ++commands;
  } else {
    assert(offset == 0xc28 && value == 1 && cmd && !delay);
    assert(fault != TIMEOUT || cmd != 0x00120000);
    cmd = 0;
    delay = 1;
    ++clears;
  }
}

static void quiet(unsigned start, unsigned end) {
  for (unsigned ms = start; ms <= end; ms += 20)
    assert(!r1_sidekey(ms));
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "between")) {
    fault = BETWEEN;
    assert(r1_key_event(0) == R1_KEY_FAULT && commands == 1 && clears == 1);
    unsigned prior = reads;
    fault = OK;
    assert(r1_key_event(499) == R1_KEY_FAULT && reads == prior);
    commands = clears = 0; /* new sample must start again at SWCID */
    assert(r1_key_event(500) == R1_KEY_IDLE && commands == 2 && clears == 2);
    return 0;
  }
  if (argc == 2) {
    const char *cases[] = {"ok", "map", "disabled", "uninit", "busy",
                           "stale", "wrong-id", "timeout", "bad-data"};
    unsigned i = 1;
    while (i < sizeof cases / sizeof *cases && strcmp(argv[1], cases[i]))
      ++i;
    assert(i < sizeof cases / sizeof *cases);
    fault = (enum fault)i;
    assert(!r1_sidekey(0));
    assert(commands == (i < WRONG_ID ? 0u : i == WRONG_ID ? 1u : 2u));
    assert(clears == commands - (fault == TIMEOUT));
    unsigned prior = reads;
    fault = OK;
    quiet(20, 100);
    level = 8;
    quiet(120, 480);
    assert(reads == prior);
    quiet(500, 2000);
    if (i < WRONG_ID) {
      assert(reads > prior && commands > 0 && commands == clears);
      level = 10;
      quiet(2020, 2140);
      level = 8;
      quiet(2160, 3340);
      assert(r1_sidekey(3360));
    } else {
      assert(reads == prior);
    }
    return 0;
  }

  if (argc == 3) {
    quiet(0, 200);
    level = 8;
    assert(r1_key_event(220) == R1_KEY_DOWN);
    assert(r1_key_event(300) == R1_KEY_IDLE);
    level = 10;
    assert(r1_key_event(320) == R1_KEY_IDLE);
    assert(r1_key_event(379) == R1_KEY_IDLE);
    assert(r1_key_event(380) == R1_KEY_CLICK);
    assert(r1_key_event(400) == R1_KEY_IDLE);
    level = 8;
    assert(r1_key_event(420) == R1_KEY_DOWN);
    for (int i = 520; i < 1620; i += 100) assert(r1_key_event(i) == R1_KEY_IDLE);
    assert(r1_key_event(1620) == R1_KEY_HOLD);
    level = 10;
    assert(r1_key_event(1640) == R1_KEY_IDLE);
    assert(r1_key_event(1740) == R1_KEY_IDLE);
    return 0;
  }
  level = 8;
  quiet(0, 1600); /* inherited hold */
  level = 10;
  quiet(1620, 1680);
  level = 8;
  quiet(1700, 2200); /* short tap */
  level = 10;
  quiet(2220, 2300);
  level = 8;
  quiet(2320, 3480);
  assert(!r1_sidekey(3519));
  assert(r1_sidekey(3520));
  quiet(3520, 5200);
  level = 10;
  quiet(5220, 5260); /* release bounce cannot re-arm */
  level = 8;
  quiet(5280, 6700);
  level = 14; /* charger bit unrelated */
  quiet(6720, 6780);
  level = 12;
  quiet(6800, 7980);
  assert(r1_sidekey(8000));
  level = 10;
  quiet(8020, 8100);
  level = 8;
  quiet(8120, 9000);
  quiet(9400, 11000); /* sampling gap */
  level = 10;
  quiet(11020, 11100);
  level = 8;
  quiet(11120, 11800);
  quiet(0, 1500); /* clock rollback */
  assert(commands == clears && commands > 0);
}
#endif
