#include "at-fields.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int at_split(struct at_fields *f, const char *line, const char *name) {
    size_t n = strlen(name);
    if (strncmp(line, name, n) || line[n] != ':') return 0;
    snprintf(f->text, sizeof f->text, "%s", line + n + 1);
    f->count = 0;
    for (char *p = f->text; p && f->count < 24;) {
        char *next = strchr(p, ',');
        if (next) *next++ = 0;
        while (*p == ' ' || *p == '"') p++;
        size_t end = strlen(p);
        while (end && (p[end - 1] == ' ' || p[end - 1] == '"')) p[--end] = 0;
        f->at[f->count++] = p;
        p = next;
    }
    return 1;
}
int at_number(const char *p) {
    char *end;
    long v = strtol(p, &end, 10);
    return end == p || *end || v < 0 || v > 1000000 ? -1 : (int)v;
}
int at_address(const char *in, char *out, size_t size) {
    unsigned part[17] = {0}, count = 0;
    char sep = strchr(in, ':') ? ':' : '.';
    int base = sep == ':' ? 16 : 10, whole = 1;
    for (const char *p = in; count < 17;) {
        char *end;
        unsigned long v = strtoul(p, &end, base);
        if (end == p || v > 255 || *p == '-' || *p == '+' || *p == ' ') { whole = 0; break; }
        part[count++] = (unsigned)v;
        if (!*end) break;
        if (*end != sep) { whole = 0; break; }
        p = end + 1;
    }
    unsigned any = 0;
    for (unsigned i = 0; i < count; i++) any |= part[i];
    if (whole && sep == '.' && count == 4) {
        if (!any) return 0;
        snprintf(out, size, "%u.%u.%u.%u", part[0], part[1], part[2], part[3]);
        return 4;
    }
    if (whole && count == 16) {
        if (!any) return 0;
        size_t n = 0;
        for (unsigned i = 0; i < 16; i += 2)
            n += (size_t)snprintf(out + n, size - n, "%s%x", i ? ":" : "", part[i] << 8 | part[i + 1]);
        return 6;
    }
    if (sep != ':' || !strcmp(in, "::") || strspn(in, "0123456789abcdefABCDEF:") != strlen(in) ||
        strlen(in) >= size) return 0;
    strcpy(out, in);
    return 6;
}
