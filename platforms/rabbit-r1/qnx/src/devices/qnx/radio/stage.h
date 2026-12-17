#ifndef MARATHON_STAGE_H
#define MARATHON_STAGE_H
#include "r1-wmt.h"
struct firmware_blob { const uint8_t *bytes; size_t size; };
/* Caller owns an ordinary 4 MiB staging buffer. Never map device registers
 * here. Input must be checked against the private stock manifest first. */
int prepare_soc1(const struct firmware_blob input[4], uint8_t *ram, size_t bytes,
                 struct r1_patch records[4]);
#endif
