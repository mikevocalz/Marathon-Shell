// SPDX-License-Identifier: MIT
// Run under the test app's existing identity. Never change credentials.
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <secpol/secpol.h>
#endif

static int check(const char *path, int permitted) {
    if (!path || path[0] != '/') return 0;
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_NOCTTY);
    if (fd < 0) return !permitted && (errno == EACCES || errno == EPERM);
    int closed = close(fd);
    return permitted && closed == 0;
}

#ifdef R1_PROBE_TEST
#include <assert.h>
#ifdef NDEBUG
#error "Tests require assertions"
#endif
int main(int argc, char **argv) {
    assert(argc == 4);
    assert(check(argv[1], 1));
    assert(!check(argv[1], 0));
    assert(!check(argv[2], 1));
    assert(check(argv[2], 0));
    assert(!check(argv[3], 0));
    assert(!check("relative", 0));
    return 0;
}
#elif defined(__QNXNTO__)
int main(int argc, char **argv) {
    if (argc != 6 || getuid() == 0 || geteuid() == 0 ||
        getgid() == 0 || getegid() == 0) return 2;
    uint32_t active = 0;
    if (secpol_get_policy_id(&active) != 0 ||
        !(active & UINT32_C(0x80000000)) || active != R1_PROBE_POLICY_ID)
        return 2;
    // Each pair names synthetic fixtures in a dedicated test image.
    static const char *labels[] = {"own-data", "other-data", "allowed-service",
                                    "restricted-service", "restricted-node"};
    int failed = 0;
    printf("policy=0x%08lx uid=%lu gid=%lu\n", (unsigned long)active,
           (unsigned long)geteuid(), (unsigned long)getegid());
    for (int i = 0; i < 5; ++i) {
        for (int j = 0; j < i; ++j)
            if (!strcmp(argv[i+1], argv[j+1])) return 2;
        int ok = check(argv[i+1], i == 0 || i == 2);
        printf("%s=%s\n", labels[i], ok ? "pass" : "fail");
        failed |= !ok;
    }
    return failed;
}
#else
#error "Production access probe requires QNX"
#endif
