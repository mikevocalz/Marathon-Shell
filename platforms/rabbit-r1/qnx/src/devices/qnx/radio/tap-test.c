#include "tap.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <process.h>
#include <unistd.h>
#include <errno.h>
static _Alignas(16) uint8_t pool[0x300000];
static uint32_t reg[0x4000/4];
static uint64_t tick(void *c){(void)c;return 1;}
static int owned(void *c){return c==reg;}
int main(void) {
    struct soc1_tx_queue q;
    struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
        .pdma=reg,.register_bytes=4096,.context=reg,.now=tick,.owned=owned,
        .lpctl=reg+0x3000/4,.data=&q};
    struct soc1_hif h;
    assert(!soc1_axi_prepare(&a,&h) && !soc1_axi_bind(&a));
    assert(!soc1_axi_start_polling(&a,100));
    struct soc1_station sta={.local={2,3,4,5,6,7},.wlan=9,.port=SOC1_AUTHENTICATING};
    struct soc1_tap tap={0};
    assert(soc1_tap_open(&tap,&sta)<0);
    sta.port=SOC1_CCMP;
    if(soc1_tap_open(&tap,&sta)) {perror("FAIL open QNX TAP");return 1;}
    assert(!strcmp(tap.name,"wlan0"));
    fprintf(stderr,"QNX TAP %s opened\n",tap.name);
    if(spawnl(P_WAIT,"/proc/boot/ifconfig","ifconfig",tap.name,"inet","192.0.2.1/24","up",(char *)0)) {
        perror("FAIL configure TAP");return 1;
    }
    const uint8_t arp[42]={255,255,255,255,255,255,2,0,0,0,0,2,8,6,
        0,1,8,0,6,4,0,1,2,0,0,0,0,2,192,0,2,2,0,0,0,0,0,0,192,0,2,1};
    unsigned sent=0;
    for(unsigned i=0;i<200;i++) {
        if(i%20==0) {
            uint32_t *d=(uint32_t *)(pool+0x140000+16*((a.raw+1)%256));
            uint8_t *p=pool+(d[0]-a.physical);
            p[0]=58;p[3]=64;p[6]=142;p[8]=9;p[9]=64;
            memcpy(p+16,arp,sizeof arp);d[1]=0xc03a0000u;
        }
        if(soc1_tap_step(&tap,&a,&sta,NULL,NULL)<0){perror("FAIL TAP step");return 1;}
        if(q.next!=sent) {
            uint32_t *d=(uint32_t *)(pool+0x241000+16*sent);
            const uint8_t *p=pool+(d[0]-a.physical)+64;
            sent++;
            if(!memcmp(p,arp+6,6) && !memcmp(p+6,sta.local,6) && p[12]==8 && p[13]==6 &&
               p[20]==0 && p[21]==2 && !memcmp(p+22,sta.local,6) &&
               !memcmp(p+28,arp+38,4) && !memcmp(p+32,arp+22,6) && !memcmp(p+38,arp+28,4)) {
                if(soc1_tap_close(&tap)) {perror("FAIL close TAP");return 1;}
                if(soc1_tap_open(&tap,&sta)) {perror("FAIL reopen TAP");return 1;}
                assert(!strcmp(tap.name,"wlan0"));
                sta.port=SOC1_CLOSED;
                assert(soc1_tap_step(&tap,&a,&sta,NULL,NULL)<0);
                if(soc1_tap_close(&tap)) {perror("FAIL close TAP");return 1;}
                puts("PASS QNX wlan0 close, reopen and closed-port rejection");
                puts("PASS QNX io-sock TAP returned an ARP reply from RX0 through TX0");
                return 0;
            }
        }
        usleep(5000);
    }
    fprintf(stderr,"FAIL TAP no ARP response, queued %u\n",sent);return 1;
}
