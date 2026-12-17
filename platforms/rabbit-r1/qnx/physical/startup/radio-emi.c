#include "radio-emi.h"
/* Rabbit MT6765 mt_emi_api.h and mpu_v1.c. Firmware reports inclusive
 * 64 KiB page numbers relative to DRAM. Region 31 is the AP fallback. */
enum { SA=0, EA=1, APC=2 };
static int policy(uint32_t lo,uint32_t hi) {
    if(!(lo&0x80000000u) || (lo&0x7f000000u) || (hi&0xff000000u)) return 0;
    for(unsigned i=0;i<16;i++) {
        unsigned permission=((i<8?lo:hi)>>(3*(i%8)))&7;
        if(permission!=((i==0 || i==2)?0u:5u)) return 0;
    }
    return 1;
}
enum r1_emi_result r1_emi_check(r1_emi_read read_reg,uint64_t base,uint32_t bytes) {
    if(!read_reg || (bytes!=0x400000 && bytes!=0x300000) ||
       (base&0xffffff) || base<0x70000000 || base>0xc0000000u-bytes) return R1_EMI_UNREADABLE;
    uint32_t first=(uint32_t)((base-0x40000000)>>16),last=first+(bytes>>16)-1;
    int match=0;
    for(unsigned i=0;i<31;i++) {
        uint32_t from=read_reg(SA,i,0),to=read_reg(EA,i,0);
        if(from>to || to>0xffffff) return R1_EMI_UNREADABLE;
        if(to<first || from>last) continue;
        if(match || from!=first || to!=last) return R1_EMI_CONFLICT;
        uint32_t lo=read_reg(APC,i,0),hi=read_reg(APC,i,1);
        if(lo>=0xfffffffcu || hi>=0xfffffffcu ||
           from!=read_reg(SA,i,0) || to!=read_reg(EA,i,0) ||
           lo!=read_reg(APC,i,0) || hi!=read_reg(APC,i,1)) return R1_EMI_UNREADABLE;
        if(!policy(lo,hi)) return R1_EMI_CONFLICT;
        match=1;
    }
    return match?R1_EMI_MATCH:R1_EMI_ABSENT;
}

#if defined(__QNXNTO__) && defined(__aarch64__) && defined(R1_EMI_STARTUP)
/* Privileged startup only, after board identification and EL1 handoff.
 * MTK_SIP_EMIMPU_CONTROL, MTK_EMIMPU_READ. No SET/CLEAR operation. */
static uint32_t monitor_read(unsigned field,unsigned region,unsigned group) {
    register uint64_t x0 __asm__("x0")=0xc200050bu;
    register uint64_t x1 __asm__("x1")=2;
    register uint64_t x2 __asm__("x2")=field;
    register uint64_t x3 __asm__("x3")=region;
    register uint64_t x4 __asm__("x4")=group;
    __asm__ volatile("mov x5,xzr\nmov x6,xzr\nmov x7,xzr\nsmc #0"
        : "+r"(x0),"+r"(x1),"+r"(x2),"+r"(x3),"+r"(x4)
        : : "x5","x6","x7","x8","x9","x10","x11","x12","x13","x14",
            "x15","x16","x17","cc","memory");
    return (uint32_t)x0;
}
enum r1_emi_result r1_emi_observe(uint64_t base,uint32_t bytes) {
    return r1_emi_check(monitor_read,base,bytes);
}
#endif
