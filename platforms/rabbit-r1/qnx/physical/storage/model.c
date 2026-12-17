/* Synthetic register and sector model for host tests and the isolated VM. */
#include "msdc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef MARATHON_INTERNAL
enum { END = 244187135, CONTROL = 2052 };
#else
enum { END = 0x7ffffff, CONTROL = 2052 };
#endif
struct fixture {
  uint32_t regs[40], offset, cmds, para_reads, fail;
  uint8_t table[16384], front[512], back[512], card[512], control[512];
  const uint8_t *block;
  int clock_fail, dat_busy, bad_copy, timeout, changing, bad_response, bad_fifo;
};
static uint32_t checksum(const uint8_t *p, size_t n) {
  uint32_t c = 0xffffffff;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (unsigned j = 0; j < 8; j++)
      c = c & 1 ? (c >> 1) ^ 0xedb88320u : c >> 1;
  }
  return ~c;
}
static void put32(uint8_t *p, uint32_t v) {
  for (int i = 0; i < 4; i++)
    p[i] = (uint8_t)(v >> (8 * i));
}
static void header(struct fixture *f, uint8_t *p, int backup) {
  memcpy(p, "EFI PART", 8);
  put32(p + 8, 65536);
  put32(p + 12, 92);
  put32(p + 16, 0);
  put32(p + 24, backup ? END : 1);
  put32(p + 32, backup ? 1 : END);
  put32(p + 40, 34);
  put32(p + 48, END - 33);
  p[56] = 32;
  put32(p + 72, backup ? END - 32 : 2);
  put32(p + 80, 128);
  put32(p + 84, 128);
  put32(p + 88, checksum(f->table, sizeof f->table));
  put32(p + 16, checksum(p, 92));
}
static void seal(struct fixture *f) {
  header(f, f->front, 0);
  header(f, f->back, 1);
}
static void part(uint8_t *p, const char *label, uint32_t first,
                 uint32_t length) {
  p[0] = 1;
  put32(p + 16, first);
  put32(p + 32, first);
  put32(p + 40, first + length - 1);
  for (unsigned i = 0; label[i]; i++)
    p[56 + 2 * i] = label[i];
}
static void init(struct fixture *f) {
  memset(f, 0, sizeof *f);
  f->regs[0] = 129;
  f->regs[2] = 65536;
  f->regs[12] = 2 << 16;
  f->card[192] = 8;
  put32(f->card + 212, END + 1);
  part(f->table, "para", 2048, 512);
  part(f->table + 128, "boot_a", 8192, 65536);
  part(f->table + 256, "boot_b", 73728, 65536);
  seal(f);
  memcpy(f->control + 4, "BCAB", 4);
  f->control[8] = 1;
  f->control[9] = 2;
  f->control[12] = 0x9e;
  f->control[14] = 0x3f;
  put32(f->control + 28, checksum(f->control, 28));
}
static uint32_t get(void *ctx, unsigned reg) {
  struct fixture *f = ctx;
  if (reg == 20 && f->block && f->offset < 512)
    return f->bad_fifo ? 255 : 64;
  if (reg == 28) {
    assert(f->block && f->offset <= 508);
    uint32_t v;
    memcpy(&v, f->block + f->offset, 4);
    f->offset += 4;
    if (f->offset == 512)
      f->regs[3] |= 4096;
    return v;
  }
  return f->regs[reg / 4];
}
static void put(void *ctx, unsigned reg, uint32_t value) {
  struct fixture *f = ctx;
  assert(reg == 0 || reg == 12 || reg == 52 || reg == 56 || reg == 80);
  if (reg == 12) {
    f->regs[3] &= ~value;
    return;
  }
  f->regs[reg / 4] = value;
  if (reg != 52)
    return;
  assert(value == (0x02000880u | (f->cmds ? 17u : 8u)));
  assert(f->regs[20] == 1 && f->regs[0] == 137);
  f->cmds++;
  if (f->dat_busy)
    f->regs[2] = 0;
  if (f->timeout)
    return;
  if (f->cmds == f->fail) {
    f->regs[3] = 0x8000;
    return;
  }
  uint32_t lba = f->regs[14];
  f->offset = 0;
  f->regs[3] = 256;
  f->regs[16] = f->bad_response ? 0x80000000 : 0x900;
  if (f->cmds == 1) {
    assert(!lba);
    f->block = f->card;
  } else if (lba == 1)
    f->block = f->front;
  else if (lba == END)
    f->block = f->back;
  else if (lba >= 2 && lba < 34)
    f->block = f->table + (lba - 2) * 512;
  else if (lba >= END - 32 && lba < END)
    f->block = f->bad_copy ? f->card : f->table + (lba - END + 32) * 512;
  else {
    assert(lba == CONTROL);
    if (++f->para_reads == 2 && f->changing)
      f->control[200] ^= 1;
    f->block = f->control;
  }
}
static uint64_t tick(void *ctx) {
  struct fixture *f = ctx;
  return f->clock_fail ? UINT64_MAX : 500;
}
static struct r1_report run(struct fixture *f) {
  struct r1_bus bus = {f, get, put, tick};
  struct r1_report report;
  r1_probe_msdc(&bus, &report);
  if (report.result != R1_OK)
    assert(!report.record.slots[0].priority &&
           !report.record.slots[1].priority);
  return report;
}
struct r1_report r1_model(void) {
  static struct fixture f;
  init(&f);
  return run(&f);
}
#ifndef R1_VM_FIXTURE
#include "slot-preview.h"
static void check_preview(void) {
  struct fixture f;
  init(&f);
  uint8_t *p = f.control, q[512], original[512];
  memcpy(p, "_b", 3);
  for (size_t i = 32; i < sizeof q; ++i)
    p[i] = (uint8_t)(i + 17);
  for (unsigned i = 0; i < 14 * 8; ++i) {
    unsigned priority = 2 + i / 8;
    p[12] = 0x90 | (priority - 1);
    p[14] = (uint8_t)(priority | (i % 8) << 4);
    put32(p + 28, checksum(p, 28));
    memcpy(q, p, sizeof q);
    memcpy(original, p, sizeof q);
    struct r1_preview out = r1_preview_b('b', p, q, sizeof q);
    assert(out.result == R1_PROJECTED && out.sector[14] == (0x90 | priority));
    assert(!memcmp(original, p, sizeof q) && !memcmp(original, q, sizeof q));
    for (size_t i = 0; i < sizeof q; ++i)
      if (i != 14 && (i < 28 || i >= 32))
        assert(out.sector[i] == p[i]);
    struct r1_boot_record record;
    assert(r1_decode_boot_record(out.sector, 32, &record));
    memcpy(q, out.sector, sizeof q);
    struct r1_preview same = r1_preview_b('b', out.sector, q, sizeof q);
    assert(same.result == R1_UNCHANGED && !memcmp(same.sector, q, sizeof q));
  }
  memcpy(q, p, sizeof q);
  assert(!r1_preview_b('a', p, q, sizeof q).result);
  assert(!r1_preview_b('?', p, q, sizeof q).result);
  assert(!r1_preview_b('b', p, p, sizeof q).result);
  assert(!r1_preview_b('b', p, q, 32).result);
  assert(!r1_preview_b('b', p, NULL, sizeof q).result);
  for (size_t i = 0; i < sizeof q; ++i) {
    q[i] ^= 1;
    assert(!r1_preview_b('b', p, q, sizeof q).result);
    q[i] ^= 1;
  }
  static const uint8_t bad[][2] = {
    {1, 'a'}, {3, 1}, {8, 2}, {9, 3}, {12, 14}, {12, 0x80},
    {13, 1}, {14, 0}, {14, 14}, {15, 1}, {28, 0}
  };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
    memcpy(p, original, sizeof q);
    if (bad[i][0] == 28)
      p[28] ^= 1;
    else {
      p[bad[i][0]] = bad[i][1];
      put32(p + 28, checksum(p, 28));
    }
    memcpy(q, p, sizeof q);
    struct r1_preview rejected = r1_preview_b('b', p, q, sizeof q);
    assert(rejected.result == R1_REFUSED);
    assert(!memcmp(rejected.sector, (uint8_t[512]){0}, sizeof q));
  }
  puts("Offline B preview preserved A and unrelated bytes for all retry counts.");
}
static void check_headers(void) {
  static const struct {
    unsigned offset, value;
    const char *reason;
  } cases[] = {{0, 0, "signature"}, {12, 96, "format"}, {16, 0, "CRC"},
               {24, 9, "sector"}, {80, 48, "count"}, {84, 64, "width"},
               {40, 10, "bounds"}, {72, 7, "table LBA"}, {56, 64, "disk IDs"},
               {40, 64, "first LBA"}, {48, END - 64, "last LBA"},
               {88, 0, "table CRC"}};
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    for (int backup = 0; backup <= 1; ++backup) {
      struct fixture f;
      init(&f);
      uint8_t *p = backup ? f.back : f.front;
      put32(p + cases[i].offset, cases[i].value);
      put32(p + 16, 0);
      put32(p + 16, checksum(p, 92));
      if (cases[i].offset == 16)
        p[16] ^= 1;
      struct r1_report r = run(&f);
      assert(r.result == R1_LAYOUT && r.scan == R1_HEADER && r.reads == 3);
      assert(!f.para_reads && f.cmds == 3);
      int mirror = cases[i].offset == 56 || cases[i].offset == 88 ||
                   cases[i].offset == 48 || (cases[i].offset == 40 && cases[i].value == 64);
      assert(r.header.copy == (mirror ? 'M' : backup ? 'B' : 'P'));
      assert(r.header.reason && !strcmp(r.header.reason, cases[i].reason));
      if (cases[i].offset == 80)
        assert(r.header.entries == 48);
    }
  }
  struct fixture f;
  init(&f);
  for (int i = 0; i < 2; ++i) {
    uint8_t *p = i ? f.back : f.front;
    memset(p + 56, 0, 16);
    put32(p + 16, 0);
    put32(p + 16, checksum(p, 92));
  }
  struct r1_report r = run(&f);
#if defined(R1_OBSERVE_BLANK_ID) && R1_OBSERVE_BLANK_ID
  assert(r.result == R1_LAYOUT && r.scan == R1_NO_DISK_ID);
  assert(f.cmds == 69 && f.para_reads == 2 && r.counters.tries[1] == 3 &&
         r.counters.successful[0] && !r.counters.successful[1]);
  struct fixture baseline = f;
  baseline.cmds = baseline.para_reads = 0;
  for (unsigned i = 1; i <= 69; ++i) {
    f = baseline;
    f.fail = i;
    r = run(&f);
    assert(r.result == R1_TRANSFER && f.cmds == i &&
           !r.counters.tries[1] && !r.counters.successful[0]);
  }
  f = baseline;
  f.changing = 1;
  assert(run(&f).scan == R1_RECORD);
  f = baseline;
  f.bad_copy = 1;
  assert(run(&f).scan == R1_TABLE && !f.para_reads);
  f = baseline;
  header(&f, f.back, 1);
  r = run(&f);
  assert(r.scan == R1_HEADER && !strcmp(r.header.reason, "disk IDs") &&
         f.cmds == 3 && !f.para_reads);
  puts("Blank GUID diagnostics passed with 69 faults and mismatched mirrors.");
#else
  assert(r.result == R1_LAYOUT && r.scan == R1_HEADER && r.header.copy == 'M');
  assert(!strcmp(r.header.reason, "no disk ID") && f.cmds == 3 && !f.para_reads);
  puts("25 header failures identified before table or slot access.");
#endif
}
int main(void) {
  struct fixture f;
  check_headers();
  check_preview();
  struct r1_report s = r1_model();
  assert(!s.header.copy && !s.header.reason);
  assert(s.result == R1_OK && s.scan == R1_SCAN_OK && s.reads == 69 &&
         s.record.slots[0].successful && s.record.slots[1].tries == 3);
  for (unsigned i = 1; i <= 69; i++) {
    init(&f);
    f.fail = i;
    assert(run(&f).result == R1_TRANSFER && f.cmds == i);
  }
  init(&f);
  f.regs[0] = 0;
  assert(run(&f).result == R1_NO_HOST && !f.cmds);
  for (int i = 0; i < 4; i++) {
    init(&f);
    f.regs[(int[]){4, 5, 15, 39}[i]] = 1;
    assert(run(&f).result == R1_BUSY && !f.cmds);
  }
  init(&f);
  f.clock_fail = 1;
  assert(run(&f).result == R1_CLOCK && !f.cmds);
  init(&f);
  f.dat_busy = 1;
  assert(run(&f).result == R1_BUSY && f.regs[0] == 137);
  init(&f);
  f.timeout = 1;
  assert(run(&f).result == R1_TIMEOUT);
  init(&f);
  f.bad_fifo = 1;
  assert(run(&f).result == R1_FIFO && f.regs[0] == 137);
  init(&f);
  f.bad_response = 1;
  assert(run(&f).result == R1_RESPONSE);
  init(&f);
  f.card[179] = 1;
  assert(run(&f).result == R1_CARD && f.cmds == 1);
  init(&f);
  f.card[61] = 1;
  assert(run(&f).result == R1_CARD);
  init(&f);
  f.front[16] ^= 1;
  assert(run(&f).scan == R1_HEADER);
  init(&f);
  f.back[16] ^= 1;
  assert(run(&f).scan == R1_HEADER);
  init(&f);
  f.bad_copy = 1;
  assert(run(&f).scan == R1_TABLE);
  init(&f);
  f.table[2] ^= 1;
  assert(run(&f).scan == R1_TABLE && !f.para_reads);
  init(&f);
  part(f.table + 384, "para", 180000, 10);
  seal(&f);
  assert(run(&f).scan == R1_PARTITIONS);
  init(&f);
  f.table[36] = 1;
  seal(&f);
  assert(run(&f).scan == R1_PARTITIONS);
  init(&f);
  put32(f.table + 40, 2049);
  seal(&f);
  assert(run(&f).scan == R1_PARTITIONS);
  init(&f);
  put32(f.table + 40, 9000);
  seal(&f);
  assert(run(&f).scan == R1_PARTITIONS);
  init(&f);
  f.table[56] = 'x';
  seal(&f);
  assert(run(&f).scan == R1_PARTITIONS);
  init(&f);
  f.control[28] ^= 1;
  assert(run(&f).scan == R1_RECORD);
  init(&f);
  f.changing = 1;
  assert(run(&f).scan == R1_RECORD);
#define SUFFIX(s) r1_boot_suffix(s, sizeof(s))
  assert(SUFFIX("test androidboot.slot_suffix=_b foo") == 'b');
  assert(SUFFIX("androidboot.slot_suffix=_a") == 'a');
  assert(SUFFIX("androidboot.slot_suffix=_a androidboot.slot_suffix=_b") ==
         '?');
  assert(SUFFIX("androidboot.slot_suffix=_bx") == '?');
  assert(SUFFIX("xandroidboot.slot_suffix=_b") == '?');
  assert(SUFFIX("androidboot.slot_suffix=_b\0foo") == '?');
  puts("Storage model passed, including I/O failures at all 69 transfers.");
}
#endif
