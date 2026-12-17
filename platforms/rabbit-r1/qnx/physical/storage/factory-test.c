#include "factory-fixture.h"
int main(void) {
    struct fixture f;
    struct r1_bus bus={&f,get,request,tick};
    struct r1_calibration cal;
    image=fopen("../../nvtest/64bit.img","rb"); assert(image);
    for(int blank=0;blank<=1;blank++) {
        prepare(&f,blank);
        assert(!r1_msdc_factory_wifi(&bus,&cal));
        assert(cal.bytes[2049]==75 && !cal.bytes[4]);
        unsigned n=f.cmds;
        for(unsigned j=1;j<=n;j++) {
            prepare(&f,blank); f.fail=j;
            assert(r1_msdc_factory_wifi(&bus,&cal)<0 && f.cmds==j);
            for(unsigned i=0;i<sizeof cal.bytes;i++) assert(!cal.bytes[i]);
        }
        printf("PASS GPT blank=%d: %u transfer failures, calibration only, no writes\n",blank,n);
    }
    prepare(&f,0); f.bad_copy=1;
    assert(r1_msdc_factory_wifi(&bus,&cal)<0);
    prepare(&f,0);part(f.table+512,"nvdata",190000,32768);seal(&f);
    assert(r1_msdc_factory_wifi(&bus,&cal)<0);
    fclose(image);
}
