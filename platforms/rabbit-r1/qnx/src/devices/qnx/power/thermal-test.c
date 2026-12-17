#include "thermal.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct r1_thermal t={0};
    assert(!r1_limits(&t,0).camera_allowed);
    int cell[]={-1,2999,3000,45000,43000,42999,55000,52000,51999,42000};
    unsigned ma[]={0,0,1000,500,500,1000,0,0,500,1000};
    for(unsigned i=0;i<10;i++){
        assert(!r1_temperature(&t,i,cell[i],40000,55000));
        struct r1_limits l=r1_limits(&t,i);
        assert(l.milliamps==ma[i] && l.millivolts==(ma[i]==1000?4400u:ma[i]?4200u:0u));
    }
    assert(!r1_temperature(&t,10,22000,53000,70000) && !r1_limits(&t,10).camera_allowed);
    assert(!r1_temperature(&t,11,22000,48000,70000) && !r1_limits(&t,11).camera_allowed);
    assert(!r1_temperature(&t,12,22000,47999,70000) && r1_limits(&t,12).camera_allowed);
    assert(!r1_limits(&t,12).milliamps && !r1_limits(&t,2012).camera_allowed);
    assert(!r1_temperature(&t,13,22000,43999,55000) && r1_limits(&t,13).milliamps==1000);
    assert(r1_temperature(&t,12,22000,41000,55000) && !r1_limits(&t,13).milliamps);
    assert(!r1_temperature(&t,14,60000,41000,55000) && r1_limits(&t,14).shutdown);
    assert(!r1_temperature(&t,15,22000,41000,55000) && r1_limits(&t,15).shutdown);
    puts("PASS thermal hysteresis, stale readings, camera lockout and shutdown latch");
}
