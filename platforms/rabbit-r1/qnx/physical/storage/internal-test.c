#define R1_VM_FIXTURE
#include "model.c"
#include "internal.h"
enum { first=18841600, count=225314752 };
static unsigned writes,offset;
static uint8_t prefix[1024],payload[512];
static void send(void *p,unsigned reg,uint32_t val) {
    struct fixture *f=p;
    uint32_t lba=f->regs[14];
    if(reg==24) {
        assert(offset<512);
        put32(payload+offset,val);offset+=4;
        if(offset==512) f->regs[3]|=4096;
        return;
    }
    if(reg!=52 || lba<first || lba>=first+count) {put(p,reg,val);return;}
    if(val==0x02002898u) {
        assert(lba==first+4096);
        writes++;offset=0;f->regs[3]=256;f->regs[16]=0x900;
        f->block=NULL;return;
    }
    assert(lba==first || lba==first+1 || lba==first+4096);
    f->regs[14]=1;
    put(p,reg,val);
    f->regs[14]=lba;
    f->block=lba==first+4096?payload:prefix+512*(lba-first);
}
static void prepare(struct fixture *f) {
    init(f);
    part(f->table+44*128,"userdata",first,count);seal(f);
}
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *fp=fopen(argv[1],"rb");
    assert(fp && fread(prefix,1,1024,fp)==1024);fclose(fp);
    struct fixture f;
    struct internal d;
    struct r1_bus bus={&f,get,send,tick};
    prepare(&f);assert(internal_open(&d,&bus));
    unsigned n=f.cmds;
    uint8_t buf[512];memset(buf,35,512);
    assert(!internal_write(&d,0,buf) && !internal_write(&d,45056,buf) &&
           !internal_write(&d,UINT32_MAX,buf) && !writes);
    assert(internal_write(&d,4096,buf) && writes==1 && !memcmp(buf,payload,512));
    memset(buf,0,512);
    assert(internal_read(&d,4096,buf) && !memcmp(buf,payload,512));
    assert(!internal_open(&d,NULL) && !internal_write(&d,4096,buf) && writes==1);
    prepare(&f);assert(internal_open(&d,&bus));
    struct r1_bus bad=bus;bad.us=NULL;
    assert(!internal_open(&d,&bad) && !internal_read(&d,4096,buf) && !internal_write(&d,4096,buf));
    for(unsigned i=1;i<=n;i++){
        prepare(&f);f.fail=i;
        assert(!internal_open(&d,&bus) && !internal_write(&d,4096,buf));
    }
    prepare(&f);f.card[33]=1;assert(!internal_open(&d,&bus));
    prepare(&f);f.bad_copy=1;assert(!internal_open(&d,&bus));
    prepare(&f);put32(f.table+44*128+32,first+1);seal(&f);assert(!internal_open(&d,&bus));
    for(int i=0;i<2;i++){
        prepare(&f);prefix[512*i]^=1;
        assert(!internal_open(&d,&bus));prefix[512*i]^=1;
    }
    assert(writes==1);
    printf("PASS MSDC0 CMD24/CMD17, %u injected failures, cache, geometry and marker guards\n",n);
}
