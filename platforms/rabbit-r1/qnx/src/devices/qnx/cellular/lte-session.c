#include "lte-session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The command order and time limits are the ones r1metal measured on a real
 * R1 (docs/hardware/modem.md): SIM ready 5.2 s after modem start, online
 * 0.7 to 1.0 s after the radio comes on. */
enum { READY_MS = 10000, ANSWER_MS = 10000, ACTIVATE_MS = 60000, INTERFACE_MS = 10000,
       REGISTER_MS = 75000, SIM_RETRY_MS = 500, SIM_TRIES = 20, WAIT_MIN = 10000, WAIT_MAX = 720000 };
static const char *const setup[] = {"ATE0Q0V1", "AT+CMEE=1", "AT+CGEREP=1,0", "AT+CEREG=1",
                                    "AT+EGTYPE=1", "AT+CFUN=4"};
static const char *const data_setup[] = {"AT+EIFCONFIG=3", "AT+EIAREG=1", "AT+EDALLOW=1"};
enum { SETUP = sizeof setup / sizeof *setup, DATA = sizeof data_setup / sizeof *data_setup };
/* Steps while connecting. */
enum { NEED_APN, ASK_APN, ACTIVATE, NEED_INTERFACE, ASK_INTERFACE, CONFIRM, DESCRIBE };

static void enter(struct lte_session *s, enum lte_state state) {
    s->state = state;
    s->step = s->tries = 0;
    s->until = 0;
}
static int command(struct lte_session *s, const char *text, unsigned ms) {
    char wire[256];
    int n = snprintf(wire, sizeof wire, "%s\r", text);
    if (n <= 0 || (size_t)n >= sizeof wire || s->write(s->context, wire, (size_t)n)) {
        enter(s, LTE_FAILED);
        return -1;
    }
    s->busy = 1;
    s->limit = s->now + ms;
    return 0;
}
static void forget(struct lte_session *s) {
    memset(&s->link, 0, sizeof s->link);
    s->interface_id = s->context_id = -1;
    s->kind = s->up = s->activated = 0;
}
static void leave(struct lte_session *s, int failed) {
    if (failed) {
        s->wait = s->wait ? s->wait * 2 : WAIT_MIN;
        if (s->wait > WAIT_MAX) s->wait = WAIT_MAX;
    } else s->wait = 0;
    enter(s, LTE_LEAVING);
}
int lte_open(struct lte_session *s, int (*write)(void *, const char *, size_t), void *ctx, uint64_t now) {
    if (!s || !write) return -1;
    memset(s, 0, sizeof *s);
    s->write = write;
    s->context = ctx;
    s->now = now;
    s->until = now + READY_MS;
    forget(s);
    return 0;
}
int lte_want(struct lte_session *s, int on, const char *apn) {
    if (!s) return -1;
    size_t n = apn ? strlen(apn) : 0;
    if (n >= sizeof s->apn) return -1;
    /* An APN is letters, digits, dots and hyphens. Nothing else may reach
     * the quoted argument of a command. */
    for (size_t i = 0; i < n; i++) {
        char c = apn[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '-')) return -1;
    }
    memcpy(s->apn, apn ? apn : "", n + 1);
    s->wanted = !!on;
    return 0;
}

/* Fields after "NAME:", trimmed and unquoted, in a private copy. */
struct fields { char text[512]; char *at[24]; unsigned count; };
static int split(struct fields *f, const char *line, const char *name) {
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
static int number(const char *p) {
    char *end;
    long v = strtol(p, &end, 10);
    return end == p || *end || v < 0 || v > 1000000 ? -1 : (int)v;
}
/* Dotted IPv4, or IPv6 as text, as 16 dotted bytes or as 16 colon bytes. */
static int address(const char *in, char *out, size_t size) {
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
static void addresses(struct lte_session *s, const struct fields *f, unsigned from) {
    char text[48];
    for (unsigned i = from; i < f->count; i++) {
        int kind = address(f->at[i], text, sizeof text);
        if (kind == 4 && !s->link.ipv4[0]) memcpy(s->link.ipv4, text, sizeof s->link.ipv4);
        if (kind == 6 && !s->link.ipv6[0]) strcpy(s->link.ipv6, text);
    }
    s->kind = (s->link.ipv4[0] ? 1 : 0) | (s->link.ipv6[0] ? 2 : 0);
    s->up = s->kind != 0;
}
static void keep_apn(struct lte_session *s, const char *apn) {
    char copy[101];
    size_t n = strcspn(apn, " ");
    const char *op = strstr(apn, ".mnc"); /* The operator's suffix. */
    if (op && (size_t)(op - apn) < n) n = (size_t)(op - apn);
    if (!n || n >= sizeof copy || strspn(apn, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") < n)
        return;
    memcpy(copy, apn, n);
    copy[n] = 0;
    strcpy(s->network_apn, copy);
}
static int active(const struct lte_session *s) {
    return s->state == LTE_SEARCHING || s->state == LTE_CONNECTING || s->state == LTE_ONLINE;
}

/* The end of the command in hand. ok is 0 for any error or silence. */
static void finished(struct lte_session *s, int ok) {
    s->busy = 0;
    switch (s->state) {
    case LTE_SETUP:
        /* An older firmware may refuse one of these. The radio must go off. */
        if (!ok && (s->step == 0 || s->step == SETUP - 1)) { enter(s, LTE_FAILED); break; }
        if (++s->step == SETUP) enter(s, LTE_SIM);
        break;
    case LTE_SIM:
        if (s->step > 0) { if (++s->step > DATA) enter(s, LTE_IDLE); break; }
        if (ok) { s->step = 1; break; }
        if (s->error == 10 || ++s->tries >= SIM_TRIES) enter(s, LTE_NO_SIM);
        else s->until = s->now + SIM_RETRY_MS;
        break;
    case LTE_SEARCHING:
        if (!ok) leave(s, 1);
        else s->until = s->now + REGISTER_MS;
        break;
    case LTE_CONNECTING:
        if (s->step == ASK_APN) {
            s->step = NEED_APN;
            if (!s->until) s->until = s->now + REGISTER_MS;
        } else if (s->step == ACTIVATE) {
            if (!ok) { leave(s, 1); break; }
            s->activated = 1;
            s->step = NEED_INTERFACE;
            s->until = s->now + INTERFACE_MS;
        } else if (s->step == ASK_INTERFACE) s->step = NEED_INTERFACE;
        else if (s->step == CONFIRM) {
            if (!ok) leave(s, 1);
            else s->step = DESCRIBE;
        } else if (s->step == DESCRIBE) {
            s->link.interface = (unsigned)s->interface_id % 100;
            if (!s->link.mtu || s->link.mtu > 1500) s->link.mtu = 1500;
            s->wait = 0;
            enter(s, LTE_ONLINE);
        }
        break;
    case LTE_LEAVING:
        /* The modem refuses to be told "down", on every connection. */
        if (++s->step < 2) break;
        forget(s);
        s->registered = 0;
        if (s->wait) { uint64_t t = s->now + s->wait; enter(s, LTE_BACKOFF); s->until = t; }
        else enter(s, LTE_IDLE);
        break;
    default: break;
    }
}

static void line(struct lte_session *s, const char *p) {
    struct fields f;
    if (!strcmp(p, "OK")) { if (s->busy) finished(s, 1); return; }
    if (!strcmp(p, "ERROR") || !strcmp(p, "NO CARRIER") || !strncmp(p, "+CME ERROR:", 11)) {
        s->error = p[0] == '+' ? (unsigned)strtoul(p + 11, NULL, 10) : 0;
        if (s->busy) finished(s, 0);
        return;
    }
    if (split(&f, p, "+EIND")) {
        if (s->state == LTE_WAITING && !strcmp(f.at[0], "128")) enter(s, LTE_SETUP);
    } else if (split(&f, p, "+CPIN")) {
        if (s->state != LTE_SIM || !strcmp(f.at[0], "READY")) return;
        s->busy = 0;
        enter(s, LTE_LOCKED);
    } else if (split(&f, p, "+CEREG")) {
        if (f.count != 1) return;
        int stat = number(f.at[0]);
        int was = s->registered;
        s->registered = stat == 1 || stat == 5;
        if (stat == 3 && active(s)) { s->busy = 0; leave(s, 1); }
        else if (stat == 0 && was && active(s)) { s->busy = 0; leave(s, 1); }
    } else if (split(&f, p, "+EIAREG")) {
        if (!strncmp(f.at[0], "ME ATTACH", 9)) {
            const char *apn = f.at[0] + 9;
            while (*apn == ' ' || *apn == '"') apn++;
            keep_apn(s, apn);
        }
    } else if (split(&f, p, "+CGEV")) {
        const char *e = f.at[0];
        const char *last = strrchr(e, ' ');
        int id = last ? number(last + 1) : -1;
        if (!strncmp(e, "ME PDN ACT", 10)) { if (s->state == LTE_CONNECTING && s->context_id < 0) s->context_id = id; }
        else if (((!strncmp(e, "NW PDN DEACT", 12) || !strncmp(e, "ME PDN DEACT", 12)) &&
                  id >= 0 && id == s->context_id) ||
                 !strncmp(e, "NW DETACH", 9) || !strncmp(e, "ME DETACH", 9)) {
            if (active(s) && s->registered) { s->busy = 0; leave(s, 1); }
        }
    } else if (split(&f, p, "+EIF") && f.count >= 2) {
        int id = number(f.at[0]);
        if (!strcmp(f.at[1], "ifup") && s->state == LTE_CONNECTING && s->activated + (s->step == ACTIVATE)) {
            s->interface_id = id;
            addresses(s, &f, 3);
        } else if (!strcmp(f.at[1], "ifdown") && id >= 0 && id == s->interface_id && active(s)) {
            s->busy = 0;
            leave(s, 1);
        } else if (!strcmp(f.at[1], "mtu") && f.count > 2 && id == s->interface_id && number(f.at[2]) > 0)
            s->link.mtu = (unsigned)number(f.at[2]);
    } else if (split(&f, p, "+EPDN")) {
        if (f.count > 6 && !strcmp(f.at[1], "new") && s->state == LTE_CONNECTING &&
            (s->step == ACTIVATE || s->step == NEED_INTERFACE || s->step == ASK_INTERFACE)) {
            s->context_id = number(f.at[0]);
            s->interface_id = number(f.at[3]);
            if (number(f.at[4]) > 0) s->link.mtu = (unsigned)number(f.at[4]);
            addresses(s, &f, 6);
        }
    } else if (split(&f, p, "+CGCONTRDP") && f.count >= 3) {
        if (s->step == ASK_APN && s->state == LTE_CONNECTING && !s->network_apn[0]) keep_apn(s, f.at[2]);
        if (s->step != DESCRIBE || s->state != LTE_CONNECTING ||
            (s->context_id >= 0 && number(f.at[0]) != s->context_id)) return;
        for (unsigned i = 5; i < 7 && i < f.count; i++) {
            char text[48];
            if (!address(f.at[i], text, sizeof text)) continue;
            char *to = s->link.dns[0][0] ? s->link.dns[1] : s->link.dns[0];
            if (!to[0]) strcpy(to, text);
        }
        if (f.count > 11 && number(f.at[11]) > 0) s->link.mtu = (unsigned)number(f.at[11]);
    }
}

void lte_receive(struct lte_session *s, const char *p, size_t n, uint64_t now) {
    if (!s || !p) return;
    s->now = now;
    for (; n; n--, p++) {
        if (*p == '\r' || *p == '\n') {
            s->line[s->line_bytes] = 0;
            if (s->line_bytes && !s->overlong) line(s, s->line);
            s->line_bytes = 0;
            s->overlong = 0;
        } else if (s->line_bytes + 1 < sizeof s->line && *p) s->line[s->line_bytes++] = *p;
        else s->overlong = 1;
    }
}

enum lte_state lte_tick(struct lte_session *s, uint64_t now) {
    if (!s) return LTE_FAILED;
    s->now = now;
    if (s->busy) {
        if (now < s->limit) return s->state;
        s->error = 0;
        finished(s, 0);
    }
    if (active(s) && !s->wanted) leave(s, 0);
    char text[200];
    switch (s->state) {
    case LTE_WAITING: if (now >= s->until) enter(s, LTE_SETUP); break;
    case LTE_SETUP: command(s, setup[s->step], ANSWER_MS); break;
    case LTE_SIM:
        if (now < s->until) break;
        command(s, s->step ? data_setup[s->step - 1] : "AT+CPIN?", ANSWER_MS);
        break;
    case LTE_BACKOFF:
        if (!s->wanted) { s->wait = 0; enter(s, LTE_IDLE); }
        else if (now >= s->until) enter(s, LTE_IDLE);
        break;
    case LTE_IDLE:
        if (!s->wanted) break;
        forget(s);
        s->registered = 0;
        enter(s, LTE_SEARCHING);
        command(s, "AT+CFUN=1", ANSWER_MS);
        break;
    case LTE_SEARCHING:
        if (s->registered) enter(s, LTE_CONNECTING);
        else if (s->until && now >= s->until) leave(s, 1);
        break;
    case LTE_CONNECTING:
        if (s->step == NEED_APN) {
            const char *apn = s->apn[0] ? s->apn : s->network_apn;
            if (apn[0]) {
                s->step = ACTIVATE;
                snprintf(text, sizeof text, "AT+EAPNACT=1,\"%s\",\"default\",0", apn);
                command(s, text, ACTIVATE_MS);
            } else if (!s->tries++) {
                s->step = ASK_APN;
                command(s, "AT+CGCONTRDP", ANSWER_MS);
            } else if (now >= s->until) leave(s, 1);
        } else if (s->step == NEED_INTERFACE) {
            if (s->up && s->interface_id >= 0) {
                s->step = CONFIRM;
                snprintf(text, sizeof text, "AT+EIF=%d,\"ifst\",\"up\",%d", s->interface_id, s->kind);
                command(s, text, ANSWER_MS);
            } else if (s->activated == 1 && s->context_id >= 0) {
                s->activated = 2; /* An attach reused as is sends no ifup. */
                s->step = ASK_INTERFACE;
                snprintf(text, sizeof text, "AT+EPDN=%d,\"ifst\",20", s->context_id);
                command(s, text, ANSWER_MS);
            } else if (now >= s->until) leave(s, 1);
        } else if (s->step == DESCRIBE) {
            if (s->context_id >= 0) snprintf(text, sizeof text, "AT+CGCONTRDP=%d", s->context_id);
            command(s, s->context_id >= 0 ? text : "AT+CGCONTRDP", ANSWER_MS);
        }
        break;
    case LTE_LEAVING:
        if (!s->step && s->interface_id >= 0 && s->kind) {
            snprintf(text, sizeof text, "AT+EIF=%d,\"ifst\",\"down\",%d", s->interface_id, s->kind);
            command(s, text, ANSWER_MS);
        } else {
            s->step = 1;
            command(s, "AT+CFUN=4", ANSWER_MS);
        }
        break;
    case LTE_ONLINE: case LTE_NO_SIM: case LTE_LOCKED: case LTE_FAILED: break;
    }
    return s->state;
}
