#include "slot-preview.h"
#include <string.h>
#include <zlib.h>

#ifdef __QNXNTO__
#error Offline preview only
#endif

struct r1_preview r1_preview_b(char suffix, const uint8_t *first,
                               const uint8_t *second, size_t bytes) {
  struct r1_preview out = {0};
  struct r1_boot_record record;
  if (suffix != 'b' || !first || !second || first == second ||
      bytes != sizeof out.sector || memcmp(first, second, bytes) ||
      memcmp(first, "_b\0", 4) || !r1_decode_boot_record(first, 32, &record))
    return out;
  struct r1_slot a = record.slots[0], b = record.slots[1];
  if (!a.successful || !a.priority || a.corrupted || b.corrupted ||
      b.priority <= a.priority)
    return out;

  memcpy(out.sector, first, bytes);
  out.result = R1_UNCHANGED;
  if (b.successful)
    return out;

  /* R1 Linux funcore slot policy, one try and success with priority intact.
   * A boot may already have consumed B's final try. */
  out.sector[14] = 0x90 | b.priority;
  uint32_t crc = (uint32_t)crc32(0, out.sector, 28);
  for (unsigned i = 0; i < 4; ++i)
    out.sector[28 + i] = (uint8_t)(crc >> (8 * i));
  out.result = R1_PROJECTED;
  return out;
}
