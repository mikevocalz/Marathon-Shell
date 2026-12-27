// SPDX-License-Identifier: MIT
#ifndef R1_SERVICE_POLICY_H
#define R1_SERVICE_POLICY_H

#include <stdint.h>
#include <stddef.h>
#ifdef __QNXNTO__
#include <secpol/secpol.h>
#endif

// A build-time constant, independent of arguments and the environment.
static inline int r1_enter_service_policy(const char *type) {
    uint32_t active = 0;
    if (secpol_get_policy_id(&active) != 0 || !(active & UINT32_C(0x80000000)) ||
        active != R1_SERVICE_POLICY_ID)
        return 0;
    return secpol_transition_type(NULL, type, SECPOL_TYPE_NAME) == 0;
}
#endif
