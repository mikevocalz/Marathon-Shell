#include "calibration.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    uint8_t input[2050];
    memset(input,0x57,sizeof input);
    input[0]=1;input[1]=8;input[197]=input[240]=1;
    struct r1_calibration c={0};
    for(size_t n=0;n<sizeof input;++n) assert(r1_calibration_copy(&c,input,n));
    assert(r1_calibration_copy(&c,input,sizeof input+1));
    input[197]=0;
    assert(r1_calibration_copy(&c,input,sizeof input));
    input[197]=1;
    assert(!r1_calibration_copy(&c,input,sizeof input));
    assert(!memcmp(c.bytes,input,4) && !memcmp(c.bytes+12,input+12,sizeof input-12));
    for(int i=4;i<12;i++) assert(!c.bytes[i] && input[i]==0x57);
    puts("PASS calibration layout, truncated records, independent 5 GHz flags, private copy, identity exclusion");
}
