#ifndef MARATHON_CCCI_STREAM_H
#define MARATHON_CCCI_STREAM_H
#include <stddef.h>
#include <stdint.h>

/* Requests the modem makes of the phone, on the file (14) and RPC (32)
 * channels. A 20-byte little-endian header, then on the first fragment a
 * parameter count and each parameter as length, bytes, padding to four. */
enum {
    CCCI_HEADER     = 20,
    CCCI_BODY       = 3456,
    CCCI_FRAGMENT   = CCCI_HEADER + CCCI_BODY,
    CCCI_REQUEST    = 65536,
    CCCI_PARAMETERS = 8,
    CCCI_SLOTS      = 5
};
struct ccci_value {
    const uint8_t *bytes;
    uint32_t       size;
};
struct ccci_request {
    uint32_t          channel, slot, operation;
    unsigned          count;
    struct ccci_value value[CCCI_PARAMETERS]; /* Into the reader's buffer. */
};
struct ccci_reader {
    uint8_t data[CCCI_SLOTS][CCCI_REQUEST];
    size_t  have[CCCI_SLOTS];
};
/* Add one fragment. 1 with *out filled when a request is whole, 0 when more
 * is due, -1 for a malformed fragment, whose slot is then emptied. The values
 * stay valid until the next fragment for the same slot. */
int ccci_read(struct ccci_reader *, uint32_t channel, const uint8_t *, size_t,
              struct ccci_request *);
/* Encode reply fragment number `part`. Returns its size, 0 past the last, -1
 * if the reply cannot be encoded. */
int ccci_reply(const struct ccci_request *, const struct ccci_value *, unsigned count,
               unsigned part, uint8_t out[CCCI_FRAGMENT]);
#endif
