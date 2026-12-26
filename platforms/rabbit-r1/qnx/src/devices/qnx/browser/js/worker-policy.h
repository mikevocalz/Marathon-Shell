// SPDX-License-Identifier: MIT
#ifndef MARATHON_R1_WORKER_POLICY_H
#define MARATHON_R1_WORKER_POLICY_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __QNXNTO__
#include <secpol/secpol.h>
#endif

// The trusted image build supplies the ID. Never accept it from page input.
_Static_assert(R1_WORKER_POLICY_ID >= 0x80000000u && R1_WORKER_POLICY_ID <= UINT32_MAX,
               "immutable policy ID required");

static inline bool r1_enter_worker_policy(void) {
    uint32_t active = 0;
    if (secpol_get_policy_id(&active) != 0 || active != R1_WORKER_POLICY_ID)
        return false;
    return secpol_transition_type(NULL, "marathon_js_t", SECPOL_TYPE_NAME) == 0;
}

#endif
