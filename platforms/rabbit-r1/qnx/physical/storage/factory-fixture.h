#pragma once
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
