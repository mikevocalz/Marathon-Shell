#include "motor-gpio.h"
#include <libfdt.h>
#include <stdio.h>
#include <string.h>
#if !defined(R1_GPIO_MODEL) && (!defined(__QNXNTO__) || !defined(__aarch64__))
#error Requires QNX ARM64 or the isolated GPIO model
#endif
static const unsigned pins[]={163,166,167,168,164,171,170};
static const char *const names[]={"vm","enn","dir","step","pdn","ms1","ms2"};
static int cell(const void *t,int node,const char *key,unsigned expected) {
    int n;
    const fdt32_t *p=fdt_getprop(t,node,key,&n);
    return p && n==4 && fdt32_to_cpu(*p)==expected;
}
static int layout(const void *t,size_t size) {
    if(!t || size<sizeof(struct fdt_header) || fdt_check_full(t,size)) return 0;
    int motor=fdt_path_offset(t,"/step_motor_ms35774");
    int pio=fdt_path_offset(t,"/pinctrl@1000b000");
    int gpio=fdt_path_offset(t,"/gpio@10005000"),n;
    if(motor<0 || pio<0 || gpio<0 || fdt_node_check_compatible(t,motor,"relmon,ms35774") ||
       fdt_stringlist_count(t,motor,"pinctrl-names")!=14) return 0;
    const char *status=fdt_getprop(t,motor,"status",&n);
    if(!status || n!=5 || memcmp(status,"okay",5)) return 0;
    const fdt32_t *r=fdt_getprop(t,gpio,"reg",&n);
    if(!r || n!=16 || r[0] || r[2] || fdt32_to_cpu(r[1])!=0x10005000 ||
       fdt32_to_cpu(r[3])!=4096) return 0;
    for(unsigned i=0;i<14;i++) {
        char key[32],name[32];
        snprintf(key,sizeof key,"pinctrl-%u",i);
        snprintf(name,sizeof name,"ms35774_%s_%s",names[i/2],i%2?"low":"high");
        const char *s=fdt_stringlist_get(t,motor,"pinctrl-names",i,&n);
        if(!s || n!=(int)strlen(name) || strcmp(s,name)) return 0;
        const fdt32_t *ph=fdt_getprop(t,motor,key,&n);
        if(!ph || n!=4) return 0;
        int node=fdt_node_offset_by_phandle(t,fdt32_to_cpu(*ph));
        if(node<0 || fdt_parent_offset(t,node)!=pio) return 0;
        int sub=fdt_subnode_offset(t,node,"pins_cmd_dat");
        if(sub<0 || !cell(t,sub,"pinmux",pins[i/2]<<8) ||
           !fdt_getprop(t,sub,i%2?"output-low":"output-high",&n) || n ||
           fdt_getprop(t,sub,i%2?"output-high":"output-low",NULL)) return 0;
    }
    return 1;
}
static int held(struct r1_swivel_io *s) {return s->exclusive(s->ctx)==1;}
static int outputs(struct r1_swivel_io *s) {
    for(unsigned i=0;i<7;i++) {
        unsigned p=pins[i];
        if(!(s->gpio[0x50/4]&(1u<<(p%32))) ||
           (s->gpio[(0x300+(p/8)*16)/4] & (15u<<(4*(p%8))))) return 0;
    }
    return 1;
}
static int drive(void *ctx,enum motor_pin pin,int v) {
    struct r1_swivel_io *s=ctx;
    if((unsigned)pin>MS2 || (v!=0 && v!=1) || !held(s)) return -1;
    unsigned mask=1u<<(pins[pin]%32);
    /* SET/CLR, never read-modify-write this bank shared with wheel reset. */
#ifdef R1_GPIO_MODEL
    if(v) s->gpio[0x150/4]|=mask;else s->gpio[0x150/4]&=~mask;
#else
    s->gpio[(v?0x154:0x158)/4]=mask;
    __asm__ volatile("dsb osh" ::: "memory");
#endif
    return !!(s->gpio[0x150/4]&mask)==v?0:-1;
}
static int safe(void *ctx) {
    struct r1_swivel_io *s=ctx;
    if(s->retired || !held(s)) return 0;
    if(!outputs(s) || s->can_move(s->ctx)!=1) {
        /* A thermal veto must still allow de-energizing owned pins. */
        if(outputs(s)) {
            (void)drive(s,ENN,1);(void)drive(s,STEP,0);(void)drive(s,VM,0);
        }
        s->retired=1;
        return 0;
    }
    return 1;
}
static int delay(void *ctx,unsigned us) {
    struct r1_swivel_io *s=ctx;
    return s->delay_us(s->ctx,us);
}
int r1_motor_bind(struct motor *m,struct r1_swivel_io *s,const void *t,size_t n) {
    if(!m || !s || !s->gpio || ((uintptr_t)s->gpio&4095) ||
       s->physical!=0x10005000 || s->bytes<4096 || !s->exclusive ||
       !s->can_move || !s->delay_us || s->retired || !layout(t,n) ||
       !held(s) || !outputs(s) || s->can_move(s->ctx)!=1 ||
       (s->gpio[0x150/4]&(1u<<3))) return -1;
    *m=(struct motor){s,safe,drive,delay,0,0};
    return 0;
}
