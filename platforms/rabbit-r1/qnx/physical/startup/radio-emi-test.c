#include "radio-emi.h"
#include <assert.h>
#include <stdio.h>
static uint32_t regs[32][4];
static int race,reads;
static uint32_t sample(unsigned field,unsigned region,unsigned group) {
    assert(region<31 && field<=2 && group<=1 && (!group || field==2));
    if(race && region==25 && field==2 && group==1 && ++reads==2) return 0;
    return regs[region][field+group];
}
static int check(void) {return r1_emi_check(sample,0xbf000000,4194304);}
int main(void) {
    assert(check()==R1_EMI_ABSENT);
    regs[25][0]=0x7f00;regs[25][1]=0x7f3f;
    regs[25][2]=0x80000000;
    for(unsigned i=0;i<16;i++) if(i!=0 && i!=2) regs[25][2+i/8]|=5u<<(3*(i%8));
    assert(check()==R1_EMI_MATCH);
    for(unsigned i=0;i<16;i++) {
        regs[25][2+i/8]^=1u<<(3*(i%8));
        assert(check()==R1_EMI_CONFLICT);
        regs[25][2+i/8]^=1u<<(3*(i%8));
    }
    regs[25][2]^=0x80000000;
    assert(check()==R1_EMI_CONFLICT);
    regs[25][2]^=0x80000000;
    regs[7][0]=regs[7][1]=0x7f3f;
    assert(check()==R1_EMI_CONFLICT);
    regs[7][0]=regs[7][1]=0;
    race=1;assert(check()==R1_EMI_UNREADABLE);race=0;
    regs[7][1]=UINT32_MAX;
    assert(check()==R1_EMI_UNREADABLE);
    regs[7][1]=0;
    regs[25][0]=0x7e00;regs[25][1]=0x7e2f;
    assert(r1_emi_check(sample,0xbe000000,3145728)==R1_EMI_MATCH);
    assert(r1_emi_check(sample,0xbe000001,3145728)==R1_EMI_UNREADABLE);
    puts("PASS MT6765 EMI readback model, bounds, lock, 16 domains, conflicts and unstable responses");
}
