/* Guest only. Feed simulated RX descriptors to the native QNX supplicant. */
#include "scan-fixture.h"
#include "qwdi-control.h"
int main(void) {
    static struct soc1_discovery d;
    struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,.pdma=regs,
        .register_bytes=4096,.context=regs,.now=step,.owned=owns};
    assert(!soc1_axi_prepare(&a,&d.hif) && !soc1_axi_bind(&a));
    regs[0x208/4]=5;
    d.radio=(struct soc1_startup){.bus=&a,.hif=&d.hif,.attempted=1,.ready=1};
    d.scanner=(struct scan_worker){.radio=&d.radio,.wait_us=wait_for_dma,
        .caps={.mac={2,3,4,5,6,7}},.region={3,0,{1,6,11}}};
    stream=1;
    struct soc1_control *s=soc1_control_open(&d);
    if(!s){perror("QWDI open failed");return 1;}
    fprintf(stderr,"QWDI ctl ready\n");
    for(unsigned i=0;i<1800;i++){
        if(soc1_control_poll(s)<0){perror("QWDI poll failed");soc1_control_close(s);return 1;}
    }
    soc1_control_close(s);
    return 0;
}
