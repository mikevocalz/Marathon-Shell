#include "bus.h"
#include "capture.h"
#include <assert.h>
#include <string.h>

#ifdef R1_CAM_I2C2
#error Never build the host tests with physical MMIO
#endif

#ifndef R1_CAM_BUS_MODEL
int main(void) {
  assert(r1_cam_i2c2(NULL, 0, NULL, 0, NULL, 0) == R1_BUS_DISABLED);
}
#else
enum fault {
  GOOD, REVOKED, LOST_CLOCK, STALE, BAD_LENGTH, LATE_PENDING,
  NO_DONE, STUCK, NACK, BAD_FIFO, RESIDUAL, LATE_ERROR, BAD_ACK,
  BACKWARD, FROZEN, EXPIRED, LATE, NO_CLOCK
};
static _Alignas(4096) uint8_t page[4096];
static struct {
  struct r1_cam_bus bus;
  enum fault fault;
  uint16_t regs[4096/2];
  unsigned reads, writes, starts, acks, polls, drains, tick, sent;
  uint8_t wire[4], reply;
} m;
#define REG(off) m.regs[(off)/2]

static int ready(void *p) {
  assert(p == &m);
  return m.fault != REVOKED && !(m.fault == LOST_CLOCK && m.starts);
}
static uint64_t now(void *p) {
  assert(p == &m);
  if (m.fault == NO_CLOCK) return UINT64_MAX;
  if (m.fault == FROZEN) return 0;
  if (m.fault == BACKWARD && m.starts) return 0;
  if ((m.fault == EXPIRED && m.sent) || (m.fault == LATE && m.acks))
    return 10001;
  return ++m.tick;
}
static void init(enum fault f) {
  memset(&m, 0, sizeof m);
  m.fault = f;
  m.bus = (struct r1_cam_bus){page, 0x11009000, sizeof page, &m, ready, now, 0};
  m.reply = 8;
  if (f == STALE) REG(0x10c) = 1;
}
uint16_t r1_bus_model_read(void *p, unsigned off, unsigned width) {
  assert(ready(p) && !(off & 1));
  assert(off == 0x24 || off == 0x224 || (off >= 0x100 && off < 0x200));
  assert(width == (off == 0x100 ? 1u : 2u));
  ++m.reads;
  if (off == 0x100) {
    assert(REG(0x10c) == 1 && !REG(0x124) && REG(0x118) == 2);
    ++m.drains;
    if (m.fault == LATE_ERROR) REG(0x10c) |= 2;
    REG(0x1f4) = m.fault == RESIDUAL ? 0x10 : 1;
    return m.reply;
  }
  if (off == 0x10c && REG(0x124) == 1) {
    ++m.polls;
    if (m.fault == NO_DONE || m.fault == FROZEN) return 0;
    if (m.fault == NACK) return 3;
    if (m.fault == STUCK || m.polls == 1) return 1;
    REG(0x124) = 0;
    REG(0x10c) = 1;
    REG(0x1f4) = m.fault == BAD_FIFO ? 0x20 : (m.reply == 0x46 ? 0x10 : 1);
    if (REG(0x118) == 1) REG(0x1f4) = 0;
  }
  return REG(off);
}
void r1_bus_model_write(void *p, unsigned off, unsigned width, uint16_t v) {
  assert(ready(p) && width == (off == 0x100 ? 1u : 2u));
  ++m.writes;
  switch (off) {
  case 0x110: assert(v == 0x28 || v == 0x3a); break;
  case 0x104: assert(v == 0x40); break;
  case 0x138: assert(v == 5); m.sent = m.polls = 0; break;
  case 0x114: if (m.fault == BAD_LENGTH) return; break;
  case 0x144: assert(v == 1); break;
  case 0x118: assert(v == 1 || v == 2); break;
  case 0x100:
    assert(m.sent < sizeof m.wire && v <= 255);
    m.wire[m.sent++] = (uint8_t)v;
    if (m.fault == LATE_PENDING) REG(0x10c) = 1;
    return;
  case 0x124:
    assert(v == 1 && !REG(0x10c) && REG(0x104) == 0x40);
    assert(m.sent == REG(0x114));
    if (m.sent == 2)
      assert(REG(0x110) == 0x3a && REG(0x118) == 2 && REG(0x144) == 1);
    else
      assert(m.sent == 4 && REG(0x110) == 0x28 && REG(0x118) == 1);
    ++m.starts;
    break;
  case 0x10c:
    assert(v == 1 && REG(off) == 1 && !REG(0x124));
    ++m.acks;
    if (m.fault != BAD_ACK) REG(off) = 0;
    return;
  default: assert(0 && "unexpected register write");
  }
  REG(off) = v;
}
static const uint8_t id[] = {0x0f, 0x17};
static int read_id(uint8_t *rx) {
  return r1_cam_i2c2(&m.bus, 0x20, id, 2, rx, 10000);
}
int main(void) {
  init(GOOD);
  struct r1_cam_owner owner = {.ctx = &m.bus, .i2c = r1_cam_i2c2};
  uint8_t rx = 0;
  assert(!read_id(&rx) && rx == 8 && !memcmp(m.wire, id, 2));
  m.reply = 0x46;
  assert(!owner.i2c(owner.ctx, 0x20, (uint8_t[]){15,22}, 2, &rx, 10000));
  assert(rx == 0x46 && m.wire[1] == 22);
  const uint8_t word[] = {0x20, 0, 0x98, 0x7a};
  assert(!owner.i2c(owner.ctx, 0x20, word, 4, NULL, 10000));
  assert(!memcmp(m.wire, word, 4) && m.starts == 3 && m.acks == 3 && m.drains == 2);
  init(GOOD);
  assert(r1_cam_i2c2(&m.bus, 0x1a, id, 2, &rx, 10000) == R1_BUS_INVALID);
  assert(r1_cam_i2c2(&m.bus, 0x20, id, 2, NULL, 10000) == R1_BUS_INVALID);
  assert(r1_cam_i2c2(&m.bus, 0x20, word, 4, &rx, 10000) == R1_BUS_INVALID);
  assert(r1_cam_i2c2(&m.bus, 0x20, id, 2, &rx, 10001) == R1_BUS_INVALID);
  assert(r1_cam_i2c2(&m.bus, 0x20, id, 2, &rx, 0) == R1_BUS_INVALID);
  --m.bus.bytes;
  assert(read_id(&rx) == R1_BUS_INVALID);
  ++m.bus.bytes;
  m.bus.physical++;
  assert(read_id(&rx) == R1_BUS_INVALID && !m.reads && !m.writes);

  init(GOOD);
  assert(r1_cam_i2c2(&m.bus, 0x20, id, 2, &rx, 1) == R1_BUS_TIMEOUT);
  assert(!m.writes && !m.reads);
  init(NACK);
  assert(r1_cam_i2c2(&m.bus, 0x20, word, 4, NULL, 10000) == R1_BUS_ERROR);
  assert(m.starts == 1 && !m.acks && !m.drains && m.bus.retired);
  unsigned busy[] = {0x24, 0x124, 0x224, 0x108, 0x110, 0x1f4};
  for (unsigned i = 0; i < sizeof busy / sizeof *busy; ++i) {
    init(GOOD);
    REG(busy[i]) = busy[i] == 0x110 ? 4 : busy[i] == 0x1f4 ? 16 : 1;
    assert(read_id(&rx) == R1_BUS_BUSY && !m.writes);
  }
  const int errors[] = {
    R1_BUS_OK, R1_BUS_UNAVAILABLE, R1_BUS_UNAVAILABLE, R1_BUS_BUSY,
    R1_BUS_CONFIG, R1_BUS_CONFIG, R1_BUS_TIMEOUT, R1_BUS_TIMEOUT,
    R1_BUS_ERROR, R1_BUS_FIFO, R1_BUS_FIFO, R1_BUS_ERROR, R1_BUS_ERROR,
    R1_BUS_TIMEOUT, R1_BUS_TIMEOUT, R1_BUS_TIMEOUT, R1_BUS_TIMEOUT, R1_BUS_TIMEOUT
  };
  for (int f = REVOKED; f <= NO_CLOCK; ++f) {
    init((enum fault)f);
    rx = 0xaa;
    assert(read_id(&rx) == errors[f] && rx == 0xaa && m.bus.retired);
    if (f == REVOKED || f == NO_CLOCK) assert(!m.reads && !m.writes);
    if (f == EXPIRED || f == LATE_PENDING || f == BAD_LENGTH) assert(!m.starts);
    if (f == NACK || f == LATE_ERROR || f == STALE) assert(!m.acks);
    if (f == FROZEN) assert(m.polls == 32768);
    unsigned accesses = m.reads + m.writes;
    assert(read_id(&rx) == R1_BUS_RETIRED && accesses == m.reads + m.writes);
  }
}
#endif
