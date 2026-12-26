#ifndef MARATHON_R1_WORKER_IDENTITY_H
#define MARATHON_R1_WORKER_IDENTITY_H

#include <grp.h>
#include <stdbool.h>
#include <stddef.h>
#include <unistd.h>

static inline bool r1_js_unprivileged(void) {
    const bool dropping_root = geteuid() == 0;
    if (dropping_root) {
        // Clear inherited supplementary privileges while still allowed to do so.
        if (setgroups(0, NULL) != 0 || setgid(65534) != 0 || setuid(65534) != 0)
            return false;
        if (getuid() != 65534 || geteuid() != 65534 || getgid() != 65534 || getegid() != 65534)
            return false;
    }

    if (getuid() == 0 || geteuid() == 0 || getgid() == 0 || getegid() == 0)
        return false;

    // A failed or unusually large group lookup cannot be treated as clean.
    gid_t     groups[64];
    const int count = getgroups((int)(sizeof(groups) / sizeof(groups[0])), groups);
    if (count < 0 || (dropping_root && count != 0))
        return false;
    for (int i = 0; i < count; ++i)
        if (groups[i] == 0)
            return false;
    return true;
}

#endif
