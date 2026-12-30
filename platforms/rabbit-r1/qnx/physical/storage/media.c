#include "media.h"
#include <string.h>

static uint32_t le32(const uint8_t *p) {
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}
static uint64_t le64(const uint8_t *p) {
  return le32(p) | (uint64_t)le32(p + 4) << 32;
}
static uint32_t update(uint32_t crc, const uint8_t *p, size_t size) {
  while (size--) {
    crc ^= *p++;
    for (int b = 0; b < 8; b++)
      crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
  }
  return crc;
}

/* Deliberately admit only the 128 x 128-byte layout with two mirrored GPTs.
 * Never derive an address from an unchecked table or an offline scatter file.
 */
static const char *header_issue(uint8_t *h, uint32_t lba, uint32_t last) {
  if (memcmp(h, "EFI PART", 8))
    return "signature";
  if (le32(h + 8) != 0x10000 || le32(h + 12) != 92 || le32(h + 20))
    return "format";
  uint32_t crc = le32(h + 16);
  memset(h + 16, 0, 4);
  if (~update(UINT32_MAX, h, 92) != crc)
    return "CRC";
  if (le64(h + 24) != lba || le64(h + 32) != (lba == 1 ? last : 1))
    return "sector";
  if (le32(h + 80) != 128)
    return "count";
  if (le32(h + 84) != 128)
    return "width";
  if (le64(h + 40) < 34 || le64(h + 48) >= last - 32 ||
      le64(h + 40) > le64(h + 48))
    return "bounds";
  if (le64(h + 72) != (lba == 1 ? 2 : last - 32))
    return "table LBA";
  return NULL;
}
static int named(const uint8_t *p, const char *ascii) {
  for (; *ascii; ++ascii, p += 2)
    if (*p != (uint8_t)*ascii || p[1])
      return 0;
  return !p[0] && !p[1];
}

struct nv_range { uint32_t first,count; const char *name; };
static enum r1_scan scan(const struct r1_media *m,struct r1_boot_record *out,
                         struct r1_header_error *error,struct r1_counters *counters,
                         struct nv_range *nv) {
  if (counters)
    *counters = (struct r1_counters){0};
  struct r1_header_error ignored;
  if (!error)
    error = &ignored;
  *error = (struct r1_header_error){0};
  if (!out)
    return R1_GEOMETRY;
  *out = (struct r1_boot_record){0};
  if (!m || !m->read || m->sectors < 131145)
    return R1_GEOMETRY;
  uint32_t last = m->sectors - 1;
  uint8_t a[512], b[512], h[512];
  if (!m->read(m->context, 1, h) || !m->read(m->context, last, b))
    return R1_IO;
  const uint8_t empty[16] = {0};
  for (unsigned i = 0; i < 2; ++i) {
    uint8_t *p = i ? b : h;
    const char *why = header_issue(p, i ? last : 1, last);
    if (why) {
      *error = (struct r1_header_error){i ? 'B' : 'P', why, le32(p + 80)};
      return R1_HEADER;
    }
  }
  /* Both header CRCs are valid here. Report the mismatched field without
   * exposing identifiers or trusting one copy over the other. */
  int blank = !memcmp(h + 56, empty, 16);
  const char *difference = NULL;
  if (le64(h + 40) != le64(b + 40))
    difference = "first LBA";
  else if (le64(h + 48) != le64(b + 48))
    difference = "last LBA";
  else if (memcmp(h + 56, b + 56, 16))
    difference = "disk IDs";
  else if (blank && !counters)
    difference = "no disk ID";
  else if (le32(h + 88) != le32(b + 88))
    difference = "table CRC";
  if (difference) {
    *error = (struct r1_header_error){'M', difference, 0};
    return R1_HEADER;
  }

  uint32_t crc = UINT32_MAX, control = 0;
  struct range {
    uint32_t start, end;
  } ranges[128];
  unsigned used = 0, found = 0;
  for (unsigned i = 0; i < 32; ++i) {
    if (!m->read(m->context, 2 + i, a) ||
        !m->read(m->context, last - 32 + i, b))
      return R1_IO;
    if (memcmp(a, b, sizeof a))
      return R1_TABLE;
    crc = update(crc, a, sizeof a);
    for (unsigned j = 0; j < 512; j += 128) {
      const uint8_t *p = a + j;
      if (!memcmp(p, empty, 16))
        continue;
      uint64_t lo = le64(p + 32), hi = le64(p + 40);
      if (lo < le64(h + 40) || hi > le64(h + 48) || lo > hi ||
          !memcmp(p + 16, empty, 16))
        return R1_PARTITIONS;
      for (unsigned n = 0; n < used; ++n)
        if (lo <= ranges[n].end && hi >= ranges[n].start)
          return R1_PARTITIONS;
      ranges[used++] = (struct range){(uint32_t)lo, (uint32_t)hi};
      if (nv && named(p+56,nv->name)) {
        if (nv->count) return R1_PARTITIONS;
        nv->first=(uint32_t)lo;
        nv->count=(uint32_t)(hi-lo+1);
      }
      unsigned bit = named(p + 56, "para")     ? 1
                     : named(p + 56, "boot_a") ? 2
                     : named(p + 56, "boot_b") ? 4
                                               : 0;
      if (!bit)
        continue;
      if ((found & bit) || (bit == 1 ? hi - lo < 4 : hi - lo != 65535))
        return R1_PARTITIONS;
      if (bit == 1)
        control = (uint32_t)lo + 4; /* para + 0x800 */
      found |= bit;
    }
  }
  if (~crc != le32(h + 88))
    return R1_TABLE;
  if (found != 7)
    return R1_PARTITIONS;
  if (!m->read(m->context, control, a) || !m->read(m->context, control, b))
    return R1_IO;
  struct r1_boot_record decoded;
  if (memcmp(a, b, sizeof a) || !r1_decode_boot_record(a, 32, &decoded))
    return R1_RECORD;
  if (blank) {
    /* Both headers have a zero GUID. Only the diagnostic reader can reach
     * this branch. Return no record or addresses, even on valid counters. */
    for (unsigned i = 0; i < 2; ++i) {
      counters->tries[i] = decoded.slots[i].tries;
      counters->successful[i] = decoded.slots[i].successful;
    }
    return R1_NO_DISK_ID;
  }
  *out = decoded;
  return R1_SCAN_OK;
}

#if !defined(R1_OBSERVE_BLANK_ID) || !R1_OBSERVE_BLANK_ID
static
#endif
enum r1_scan r1_observe_media(const struct r1_media *m,
                              struct r1_boot_record *out,
                              struct r1_header_error *error,
                              struct r1_counters *counters) {
  return scan(m,out,error,counters,NULL);
}

#ifdef R1_NVDATA_READ
#include "../../src/devices/qnx/radio/nvdata.h"
static int find_nvdata(const struct r1_media *m,struct nv_range *nv) {
  *nv=(struct nv_range){.name="nvdata"};
  struct r1_boot_record ignored;
  struct r1_counters counters;
  enum r1_scan result=scan(m,&ignored,NULL,&counters,nv);
  /* A blank disk GUID never enables writes or exposes a record. Require
   * the same independent GPT checks even for these read-only paths. */
  return (result!=R1_SCAN_OK && result!=R1_NO_DISK_ID) || !nv->count ? -1 : 0;
}
int r1_read_factory_wifi(const struct r1_media *m,struct r1_calibration *out) {
  if (!out) return -1;
  memset(out,0,sizeof *out);
  struct nv_range nv;
  return find_nvdata(m,&nv) ? -1 : soc1_nvdata(m,nv.first,nv.count,out);
}
int r1_read_factory_bluetooth(const struct r1_media *m,uint8_t out[6]) {
  if (!out) return -1;
  memset(out,0,6);
  struct nv_range nv;
  return find_nvdata(m,&nv) ? -1 : soc1_nvdata_bluetooth(m,nv.first,nv.count,out);
}
#endif

enum r1_scan r1_scan_media_detail(const struct r1_media *m,
                                 struct r1_boot_record *out,
                                 struct r1_header_error *error) {
  return r1_observe_media(m, out, error, NULL);
}

enum r1_scan r1_scan_media(const struct r1_media *m,
                           struct r1_boot_record *out) {
  return r1_scan_media_detail(m, out, NULL);
}

/* The running slot comes from the loader, never from priority or retry count.
 */
char r1_boot_suffix(const char *p, size_t n) {
  const char key[] = "androidboot.slot_suffix=";
  if (!p || !n || n > 65536 || p[n - 1] || memchr(p, 0, n - 1))
    return '?';
  char slot = '?';
  for (size_t i = 0; i < n - 1;) {
    if (p[i] == ' ' || p[i] == '\t') {
      i++;
      continue;
    }
    size_t start = i;
    while (i < n - 1 && p[i] != ' ' && p[i] != '\t') {
      if ((unsigned char)p[i] < 32 || p[i] == '"' || p[i] == 39)
        return '?';
      ++i;
    }
    if (i - start < sizeof key - 1 || memcmp(p + start, key, sizeof key - 1))
      continue;
    if (slot != '?' || i - start != sizeof key + 1 || p[i - 2] != '_' ||
        (p[i - 1] != 'a' && p[i - 1] != 'b'))
      return '?';
    slot = p[i - 1];
  }
  return slot;
}

#ifdef MARATHON_INTERNAL
int marathon_layout(const struct r1_media *m) {
  struct nv_range area={.name="userdata"};
  struct r1_boot_record record;
  struct r1_counters counters;
  enum r1_scan r=scan(m,&record,NULL,&counters,&area);
  /* Both GPTs, fixed Rabbit geometry, the boot record, and both application
     markers must match. A blank OEM disk GUID alone cannot identify a disk. */
  return (r==R1_SCAN_OK || r==R1_NO_DISK_ID) &&
         area.first==18841600 && area.count==225314752;
}
#endif
