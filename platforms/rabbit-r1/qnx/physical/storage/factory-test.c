#define R1_VM_FIXTURE 1
#include "model.c"
#include "../../src/devices/qnx/radio/calibration.h"
static FILE *image;
static uint8_t sector[512];
static void request(void *ctx,unsigned reg,unsigned value) {
    struct fixture *f=ctx;
    uint32_t lba=f->regs[14];
    if(reg!=52 || lba<150000 || lba>=182768) {put(ctx,reg,value);return;}
    assert(value==(0x02000880u|17u));
    assert(!fseek(image,(long)(lba-150000)*512,SEEK_SET));
    assert(fread(sector,1,512,image)==512);
    f->regs[14]=1;
    put(ctx,reg,value);
    f->regs[14]=lba;
    f->block=sector;
}
static void prepare(struct fixture *f,int blank) {
    init(f);
    part(f->table+384,"nvdata",150000,32768);
    seal(f);
    if(blank) {
        for(int i=0;i<2;i++) {
            uint8_t *p=i?f->back:f->front;
            memset(p+56,0,16); put32(p+16,0); put32(p+16,checksum(p,92));
        }
    }
}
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
