#include <stdlib.h>
/* Isolated host test. Real controller transfer routines, RAM instead of MMIO. */
#define R1_VM_FIXTURE
#include "model.c"
#include "internal.h"
static struct fixture f;
static struct internal dev;
static uint8_t *bytes;
static unsigned pos;
static void mmio(void *p,unsigned reg,uint32_t v) {
    const unsigned first=18841600;
    unsigned lba=f.regs[14];
    if(reg==24) {
        if(lba<first+4096 || lba>=first+45056 || pos>=512) abort();
        put32(bytes+(lba-first)*512+pos,v);pos+=4;
        if(pos==512) f.regs[3]|=4096;
        return;
    }
    if(reg!=52 || lba<first || lba>=first+45056){put(p,reg,v);return;}
    if(v==0x02002898u){
        pos=0;f.regs[3]=256;f.regs[16]=0x900;f.block=NULL;return;
    }
    if(v!=0x02000891u) abort();
    f.regs[14]=1;
    put(p,reg,v);
    f.regs[14]=lba;
    f.block=bytes+(lba-first)*512;
}
void *r1_test_open(void *data,size_t size) {
    if(size!=45056*512) return NULL;
    bytes=data;init(&f);
    part(f.table+44*128,"userdata",18841600,225314752);seal(&f);
    struct r1_bus b={&f,get,mmio,tick};
    return internal_open(&dev,&b)?&dev:NULL;
}
int r1_test_read(void *ctx,uint32_t n,void *dst) {return internal_read(ctx,n,dst);}
int r1_test_write(void *ctx,uint32_t n,const void *src) {return internal_write(ctx,n,src);}
