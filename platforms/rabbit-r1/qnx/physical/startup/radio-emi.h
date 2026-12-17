#pragma once
#include <stdint.h>
/* MT6765 startup only. A match reports the observed locked region policy.
 * It does not grant DMA ownership or authorize changing protection. */
typedef uint32_t (*r1_emi_read)(unsigned field,unsigned region,unsigned group);
enum r1_emi_result {
    R1_EMI_MATCH, R1_EMI_ABSENT, R1_EMI_CONFLICT, R1_EMI_UNREADABLE
};
enum r1_emi_result r1_emi_check(r1_emi_read,uint64_t base,uint32_t bytes);
#if defined(__QNXNTO__) && defined(__aarch64__) && defined(R1_EMI_STARTUP)
enum r1_emi_result r1_emi_observe(uint64_t base,uint32_t bytes);
#endif
/* Private syspage entry. Diagnostic observations only. */
#define R1_EMI_TAG 0x5231454d
