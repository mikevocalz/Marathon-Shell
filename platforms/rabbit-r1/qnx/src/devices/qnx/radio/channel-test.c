#include "discovery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static _Alignas(16) uint8_t pool[0x300000];
static uint32_t regs[0x4000/4];
static unsigned commands,events,mode,token;
static int owns(void *ctx){return ctx==regs;}
static int wait_us(void *ctx,unsigned us){assert(ctx==regs && us<=1000);return -1;}
static void reply(unsigned id) {
    uint32_t *d=(uint32_t *)(pool+4096+16*events++);
    uint8_t *p=pool+(d[0]-0xbe000000);
    memset(p,0,52);
    p[0]=52;p[3]=224;p[16]=36;p[19]=224;p[20]=16;
    p[29]=id;p[30]=mode==1;p[31]=mode==2?11:6;p[33]=1;
    p[40]=100;p[42]=mode==3;
    d[1]=0xc0340000;
}
static uint64_t tick(void *ctx) {
    assert(ctx==regs);
    if(regs[0x3f8/4]!=commands) {
        uint32_t *t=(uint32_t *)(pool+0xa0000+commands*16);
        uint8_t *p=pool+(t[0]-0xbe000000),*b=p+64;
        assert(p[39]==commands+1 && p[38]==1 && p[42]==3);
        switch(commands) {
        case 0:case 5:
            assert(p[36]==15 && b[8]==2 && b[9]==1 && b[12]==1 && b[16]==2);
            assert(b[20]==6 && b[24]==(commands?2:0) && b[28]==36 && b[32]==10);
            break;
        case 1:case 4:
            assert(p[36]==17 && p[0]==76 && !b[0] && b[1]==(commands==1));
            assert(!b[2] && b[3]==1 && b[4]==2 && b[9]==9 && b[10]==7);
            break;
        case 2:
            assert(p[36]==28 && p[0]==88 && !b[0] && !b[2] && b[3]==6 && b[5]==1);
            assert(b[12]==0xe8 && b[13]==3);
            token=b[1];
            if(mode==4) reply(token-1);
            if(mode!=5) reply(token);
            break;
        case 6:assert(p[36]==17 && !b[0] && b[1]==1 && !b[3] && b[4]==2 && !b[10]);break;
        case 3:assert(p[36]==28 && b[2]==1 && b[1]==token);break;
        default:assert(0);
        }
        t[1]|=0x80000000u;commands++;
    }
    return 100;
}
int main(void) {
    for(mode=0;mode<6;mode++) {
        memset(regs,0,sizeof regs);
        commands=events=0;
        struct soc1_tx_queue q;
        struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
            .pdma=regs,.register_bytes=4096,.context=regs,.now=tick,.owned=owns,
            .lpctl=regs+0x3000/4,.data=&q};
        struct soc1_discovery d={.policy={{'U','S'},{3,1,{1,6,36}},{0,0,8}}};
        d.scanner.region=d.policy.channels;
        d.scanner.caps.mac[0]=2;d.scanner.caps.mac[5]=9;
        d.scanner.radio=&d.radio;d.scanner.wait_us=wait_us;
        d.radio.bus=&a;d.radio.hif=&d.hif;d.radio.ready=1;
        assert(!soc1_axi_prepare(&a,&d.hif) && !soc1_axi_bind(&a));
        assert(!soc1_axi_start_polling(&a,1000000));
        struct soc1_channel lease={0};
        assert(soc1_acquire_channel(&d,&lease,36,1,7,1000100)<0);
        assert(soc1_acquire_channel(&d,&lease,11,1,7,1000100)<0 && !commands);
        int rc=soc1_acquire_channel(&d,&lease,6,1,7,1000100);
        if(!mode || mode==4) {
            assert(!rc && lease.until==100100 && d.radio.channel_active && d.channel==&lease && commands==3);
            assert(soc1_acquire_channel(&d,&lease,6,1,7,1000100)<0);
            assert(!soc1_release_channel(&d,&lease,1000100));
        } else assert(rc<0);
        assert(!a.poisoned && commands==7 && !d.channel && !d.radio.channel_active && !lease.until);
    }
    puts("PASS SOC1 BSS activation, channel grant, stale token, denial, deadline, abort and passive restoration");
}
