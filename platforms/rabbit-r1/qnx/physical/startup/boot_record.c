#include "boot_record.h"
#include <string.h>

/* AOSP bootloader_message.h. Use bytes, independent of compiler bitfields. */
static uint32_t crc32_le(const uint8_t *data, size_t len) {
  uint32_t crc = UINT32_MAX;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b)
      crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
  }
  return ~crc;
}

int r1_decode_boot_record(const uint8_t *p, size_t len,
                          struct r1_boot_record *out) {
  if (!out)
    return 0;
  *out = (struct r1_boot_record){0};
  if (!p || len != 32 || memcmp(p + 4, "BCAB", 4) || p[8] != 1 ||
      (p[9] & 7) != 2)
    return 0;
  uint32_t crc = crc32_le(p, 28);
  for (unsigned j = 0; j < 4; ++j)
    if (p[28 + j] != (uint8_t)(crc >> (8 * j)))
      return 0;
  for (unsigned i = 0; i < 2; ++i) {
    unsigned status = p[12 + 2 * i];
    out->slots[i] = (struct r1_slot){status & 15, (status >> 4) & 7,
                                     status >> 7, p[13 + 2 * i] & 1};
  }
  return 1;
}
