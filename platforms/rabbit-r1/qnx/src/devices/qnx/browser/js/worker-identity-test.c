#include <assert.h>
#include <grp.h>
#include <unistd.h>

static uid_t uid, euid;
static gid_t gid, egid, supplementary;
static int count, calls, failure;

static uid_t fake_getuid(void) { return uid; }
static uid_t fake_geteuid(void) { return euid; }
static gid_t fake_getgid(void) { return gid; }
static gid_t fake_getegid(void) { return egid; }
static int fake_getgroups(int capacity, gid_t *out) {
    if (count < 0 || count > capacity) return -1;
    if (count > 0) out[0] = supplementary;
    return count;
}
static int fake_setgroups(size_t n, const gid_t *groups) {
    assert(n == 0 && groups == NULL && ++calls == 1);
    if (failure == 1) return -1;
    if (failure != 4) count = 0;
    return 0;
}
static int fake_setgid(gid_t value) {
    assert(value == 65534 && ++calls == 2);
    if (failure == 2) return -1;
    gid = egid = value;
    return 0;
}
static int fake_setuid(uid_t value) {
    assert(value == 65534 && ++calls == 3);
    if (failure == 3) return -1;
    if (failure != 5) uid = euid = value;
    return 0;
}

#define getuid fake_getuid
#define geteuid fake_geteuid
#define getgid fake_getgid
#define getegid fake_getegid
#define getgroups fake_getgroups
#define setgroups fake_setgroups
#define setgid fake_setgid
#define setuid fake_setuid
#include "worker-identity.h"

static void root(void) {
    uid = euid = gid = egid = supplementary = 0;
    calls = 0;
    count = 1;
}
int main(void) {
    root();
    assert(r1_js_unprivileged() && calls == 3);
    for (failure = 1; failure <= 5; ++failure) {
        root();
        assert(!r1_js_unprivileged());
    }
    uid = euid = gid = egid = 1000;
    calls = 0;
    count = 1;
    supplementary = 1000;
    assert(r1_js_unprivileged() && calls == 0);
    supplementary = 0;
    assert(!r1_js_unprivileged());
    count = 0;
    egid = 0;
    assert(!r1_js_unprivileged());
    egid = 1000;
    uid = 0;
    assert(!r1_js_unprivileged());
    uid = 1000;
    count = -1;
    assert(!r1_js_unprivileged());
    count = 65;
    assert(!r1_js_unprivileged());
}
