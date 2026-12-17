#ifndef R1_BOOT_RECORD_H
#define R1_BOOT_RECORD_H

#include <stddef.h>
#include <stdint.h>

/* Pure decoder for a 32-byte AOSP bootloader_control record. The caller
 * must identify the internal boot device independently. No block I/O. */
struct r1_slot {
  unsigned priority, tries, successful, corrupted;
};
struct r1_boot_record {
  struct r1_slot slots[2];
};

int r1_decode_boot_record(const uint8_t *record, size_t len,
                          struct r1_boot_record *out);

#endif
