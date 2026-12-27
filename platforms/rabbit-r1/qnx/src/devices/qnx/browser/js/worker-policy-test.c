// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdint.h>
#include <string.h>

#define R1_WORKER_POLICY_ID 0x80001234u
#define SECPOL_TYPE_NAME 1u

static uint32_t policy;
static int query_error, transition_error, attempts;

static int secpol_get_policy_id(uint32_t *out) {
    *out = policy;
    return query_error;
}

static int secpol_transition_type(void *handle, const char *name, uint32_t flags) {
    assert(handle == NULL && strcmp(name, "marathon_js_t") == 0);
    assert(flags == SECPOL_TYPE_NAME);
    ++attempts;
    return transition_error;
}

#include "worker-policy.h"

int main(void) {
    assert(!r1_enter_worker_policy());
    policy = 0x1234;
    assert(!r1_enter_worker_policy());
    policy = 0x80001235u;
    assert(!r1_enter_worker_policy());
    policy = R1_WORKER_POLICY_ID;
    query_error = -1;
    assert(!r1_enter_worker_policy());
    assert(attempts == 0);
    query_error = 0;
    transition_error = -1;
    assert(!r1_enter_worker_policy());
    transition_error = 0;
    assert(r1_enter_worker_policy());
    assert(attempts == 2);
    return 0;
}
