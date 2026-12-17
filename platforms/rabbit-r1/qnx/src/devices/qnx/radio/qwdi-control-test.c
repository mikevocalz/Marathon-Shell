/* Guest only. Feed simulated RX descriptors to the native QNX supplicant. */
#include "scan-fixture.h"
#include "qwdi-control.h"
/* A public EAP Request/Identity with no credentials. The real guest
 * supplicant should receive this only from the selected peer. */
static void identity(struct soc1_axi *a,unsigned peer) {
    uint32_t *d=(uint32_t *)(pool+0x140000+16*((a->raw+1)%256));
    assert(d[1]==0x10000000);
    uint8_t *p=pool+(d[0]-a->physical);
    const uint8_t frame[]={2,3,4,5,6,7,2,0,0,0,0,peer,0x88,0x8e,2,0,0,5,1,7,0,5,1};
    memset(p,0,64);
    p[0]=16+sizeof frame;p[3]=64;p[6]=142;p[8]=9;
    memcpy(p+16,frame,sizeof frame);
    d[1]=0xc0000000u|((unsigned)p[0]<<16);
}
int main(void) {
    static struct soc1_discovery d;
    struct soc1_tx_queue queue;
    struct soc1_axi a={.data=&queue,.lpctl=regs+0x3000/4,.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,.pdma=regs,
        .register_bytes=4096,.context=regs,.now=step,.owned=owns};
    assert(!soc1_axi_prepare(&a,&d.hif) && !soc1_axi_bind(&a));
    assert(!soc1_axi_start_polling(&a,1000));
    d.radio=(struct soc1_startup){.bus=&a,.hif=&d.hif,.attempted=1,.ready=1};
    d.scanner=(struct scan_worker){.radio=&d.radio,.wait_us=wait_for_dma,
        .caps={.mac={2,3,4,5,6,7}},.region={3,0,{1,6,11}}};
    stream=1;
    struct soc1_control *s=soc1_control_open(&d);
    if(!s){perror("QWDI open failed");return 1;}
    fprintf(stderr,"QWDI ctl ready\n");
    unsigned scanned=0;
    for(unsigned i=0;i<1800;i++){
        if(soc1_control_poll(s)<0){perror("QWDI poll failed");soc1_control_close(s);return 1;}
        if(tx && ++scanned==50) {
            struct soc1_channel ch={.active=1,.number=6,.until=UINT64_MAX};
            struct soc1_join j={.phase=JOIN_EAPOL,.aid=1,
                .station={.local={2,3,4,5,6,7},.wlan=9,.port=SOC1_AUTHENTICATING},
                .ap={.channel=6,.mac={2,0,0,0,0,1}}};
            assert(soc1_control_eapol(s,&j)<0);
            d.channel=&ch;d.radio.channel_active=1;
            identity(&a,2);
            assert(soc1_control_eapol(s,&j)==1);
            identity(&a,1);
            assert(soc1_control_eapol(s,&j)==1);
            ch.until=ticks;
            assert(soc1_control_eapol(s,&j)<0);
            d.channel=NULL;d.radio.channel_active=0;
            fprintf(stderr,"PASS QWDI EAPOL guest RX and expired grant rejection\n");
        }
    }
    soc1_control_close(s);
    return 0;
}
