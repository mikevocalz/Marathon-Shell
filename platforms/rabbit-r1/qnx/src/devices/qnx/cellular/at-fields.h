#ifndef MARATHON_AT_FIELDS_H
#define MARATHON_AT_FIELDS_H
#include <stddef.h>

/* The comma-separated fields of one modem response line. */
struct at_fields {
    char     text[512];
    char    *at[24];
    unsigned count;
};
/* Fields after "NAME:", trimmed and unquoted, in a private copy. 0 when the
 * line is not NAME's. */
int at_split(struct at_fields *, const char *line, const char *name);
/* A decimal number from 0 to 1000000, or -1. */
int at_number(const char *);
/* Dotted IPv4, or IPv6 as text, as 16 dotted bytes or as 16 colon bytes.
 * Returns 4 or 6 with the text in out, or 0 for none or an all-zero address. */
int at_address(const char *in, char *out, size_t size);
#endif
