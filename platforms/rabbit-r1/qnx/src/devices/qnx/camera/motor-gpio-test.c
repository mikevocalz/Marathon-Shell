#include "motor-gpio.h"
#include <assert.h>
#include <libfdt.h>
#include <stdio.h>
static _Alignas(4096) uint32_t regs[1024];
static _Alignas(8) unsigned char tree[262144];
static int own=1,allow=1,steps,trip;
static int held(void *p){(void)p;return own;}
static int power(void *p){(void)p;return allow;}
static int wait_us(void *p,unsigned us){
    (void)p;
    if(us==360 && ++steps==trip) allow=0;
    return 0;
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t size=fread(tree,1,sizeof tree,f);fclose(f);
    struct motor m={0};
    struct r1_swivel_io s={regs,0x10005000,4096,NULL,held,power,wait_us,0};
    const unsigned wheel=1u<<13;
    regs[0x150/4]=wheel;
    assert(r1_motor_bind(&m,&s,tree,size));
    regs[0x50/4]=0xfff8;
    regs[0x450/4]=1;
    assert(r1_motor_bind(&m,&s,tree,size));
    regs[0x450/4]=0;
    own=0;assert(r1_motor_bind(&m,&s,tree,size));own=1;
    assert(!r1_motor_bind(&m,&s,tree,size) && !swivel_home(&m));
    assert(m.angle==90 && steps==1620 && (regs[0x150/4]&wheel));
    trip=steps+9;
    assert(swivel(&m,180)<0 && s.retired && !m.known);
    assert((regs[0x150/4]&(wheel|0x148))==(wheel|0x40));
    s.retired=0;allow=1;
    int node=fdt_path_offset(tree,"/pinctrl@1000b000/ms35774_step_high@6/pins_cmd_dat");
    assert(node>=0 && !fdt_setprop_inplace_u32(tree,node,"pinmux",173u<<8));
    assert(r1_motor_bind(&m,&s,tree,size));
    puts("PASS 14 R1 pin states, mux, lease, step veto, power cutoff and wheel isolation");
}
