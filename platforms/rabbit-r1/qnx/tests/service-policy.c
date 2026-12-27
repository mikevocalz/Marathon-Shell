// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdint.h>
#include <string.h>
#define R1_SERVICE_POLICY_ID 0x81234567u
#define SECPOL_TYPE_NAME 1u
static uint32_t active;
static int query, transition, calls;
static const char *expected;
static int secpol_get_policy_id(uint32_t *out) {
    *out = active;
    return query;
}
static int secpol_transition_type(void *file, const char *name, uint32_t mode) {
    assert(!file && mode == SECPOL_TYPE_NAME && !strcmp(name, expected));
    ++calls;
    return transition;
}
#include "../service-policy.h"
int main(void) {
    const char *types[] = {"marathon_shell_t", "marathon_dns_t", "marathon_clock_t"};
    for (unsigned i = 0; i < 3; ++i) {
        expected = types[i];
        calls = query = 0;
        active = 0;
        assert(!r1_enter_service_policy(expected));
        active = 0x01234567;
        assert(!r1_enter_service_policy(expected));
        active = R1_SERVICE_POLICY_ID + 1;
        assert(!r1_enter_service_policy(expected));
        active = R1_SERVICE_POLICY_ID;
        query = -1;
        assert(!r1_enter_service_policy(expected));
        assert(!calls);
        query = 0;
        transition = -1;
        assert(!r1_enter_service_policy(expected));
        transition = 0;
        assert(r1_enter_service_policy(expected));
        assert(calls == 2);
    }
}
