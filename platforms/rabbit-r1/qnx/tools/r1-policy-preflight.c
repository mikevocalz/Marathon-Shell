// SPDX-License-Identifier: MIT
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__QNXNTO__) && !defined(R1_POLICY_TEST)
#include <secpol/secpol.h>
#endif

#define IMMUTABLE_POLICY UINT32_C(0x80000000)

static bool expected_id(const char *input, uint32_t *result) {
    if (!input || input[0] != '0' || input[1] != 'x' || strlen(input) != 10)
        return false;
    const char *digits = input + 2;
    if (strspn(digits, "0123456789abcdefABCDEF") != 8) return false;
    errno = 0;
    const unsigned long long number = strtoull(digits, NULL, 16);
    if (errno || number > UINT32_MAX || !(number & IMMUTABLE_POLICY))
        return false;
    *result = (uint32_t)number;
    return true;
}

enum policy_result { MATCH, NO_POLICY, MUTABLE_POLICY, WRONG_POLICY };

static enum policy_result compare_policy(uint32_t expected, uint32_t active) {
    if (!active) return NO_POLICY;
    if (!(active & IMMUTABLE_POLICY)) return MUTABLE_POLICY;
    if (active != expected) return WRONG_POLICY;
    return MATCH;
}

#if defined(R1_POLICY_TEST)
#include <assert.h>
int main(void) {
    uint32_t expected = 0;
    assert(!expected_id(NULL, &expected));
    assert(!expected_id("0", &expected));
    assert(!expected_id("0x00000001", &expected));
    assert(!expected_id("0x8abcdefg", &expected));
    assert(!expected_id("0x8abcdef01", &expected));
    assert(expected_id("0x8AbCdEf0", &expected));
    assert(expected == UINT32_C(0x8abcdef0));
    assert(compare_policy(expected, 0) == NO_POLICY);
    assert(compare_policy(expected, UINT32_C(0x0abcdef0)) == MUTABLE_POLICY);
    assert(compare_policy(expected, UINT32_C(0x8abcdef1)) == WRONG_POLICY);
    assert(compare_policy(expected, UINT32_C(0x8abcdef0)) == MATCH);
    puts("PASS: policy preflight rejects absent, mutable and mismatched policies");
    return 0;
}
#elif defined(__QNXNTO__)
int main(int argc, char **argv) {
    uint32_t expected = 0;
    if (argc != 2 || !expected_id(argv[1], &expected)) {
        fputs("usage: r1-policy-preflight 0x<8-hex-digit immutable policy ID>\n", stderr);
        return 2;
    }
    uint32_t active = 0;
    if (secpol_get_policy_id(&active) != 0) {
        perror("r1-policy-preflight: cannot query the active policy");
        return 2;
    }
    switch (compare_policy(expected, active)) {
    case NO_POLICY:
        fputs("FAIL: no active QNX security policy\n", stderr);
        return 1;
    case MUTABLE_POLICY:
        fputs("FAIL: active QNX security policy is mutable\n", stderr);
        return 1;
    case WRONG_POLICY:
        fprintf(stderr, "FAIL: active policy 0x%08" PRIx32
                " does not match 0x%08" PRIx32 "\n", active, expected);
        return 1;
    case MATCH:
        printf("PASS: active immutable QNX policy ID matches 0x%08" PRIx32 "\n", active);
        return 0;
    }
    return 2;
}
#else
#error "Build against QNX SDP 8 or define R1_POLICY_TEST for the host fixture."
#endif
