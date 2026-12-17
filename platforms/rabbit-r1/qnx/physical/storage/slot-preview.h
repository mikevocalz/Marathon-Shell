#ifndef R1_SLOT_PREVIEW_H
#define R1_SLOT_PREVIEW_H
#include "../startup/boot_record.h"

/* Offline model only. No storage access or device address. A valid preview
 * proves a byte transformation, never boot health or authority to persist it.
 * Require two independently read, identical sectors and the loader suffix. */
struct r1_preview {
  enum { R1_REFUSED, R1_UNCHANGED, R1_PROJECTED } result;
  uint8_t sector[512];
};
struct r1_preview r1_preview_b(char suffix, const uint8_t *first,
                               const uint8_t *second, size_t bytes);
#endif
