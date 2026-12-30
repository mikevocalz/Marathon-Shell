#include "scan-fixture.h"
int main(void) {
    struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
        .pdma=regs,.register_bytes=4096,.context=regs,.now=step,.owned=owns};
    struct soc1_hif h;
    struct soc1_startup s={.bus=&a,.hif=&h,.attempted=1,.ready=1};
    assert(!soc1_axi_prepare(&a,&h) && !soc1_axi_bind(&a));regs[0x208/4]=5;
    assert(soc1_passive(&s,0,0,100)<0 && !tx);
    for(unsigned i=0;i<300;i++) assert(!soc1_passive(&s,i,0x421,20000));
    uint8_t b[48]={[0]=128,[16]=2,[34]=16,[36]=0,3,'a',0,'b',3,1,6,48,2,1,0};
    struct soc1_ap ap;
    assert(!soc1_beacon(b,sizeof b,6,&ap) && ap.length==3 && ap.ssid[2]=='b' && ap.rsn && ap.privacy);
    assert(soc1_beacon(b,sizeof b,1,&ap)<0 && soc1_beacon(b,47,6,&ap)<0);
    for(unsigned i=0;i<sizeof b;i++){uint8_t old=b[i];b[i]=255;(void)soc1_beacon(b,sizeof b,6,&ap);b[i]=old;}
    struct soc1_networks list={0};
    for(unsigned i=0;i<300;i++) {
        unsigned k=i%256;
        uint32_t *d=(uint32_t *)(pool+0x140000+16*k);
        assert(d[1]==0x10000000);
        uint8_t *packet=pool+(d[0]-a.physical);
        memset(packet,0,130);
        packet[0]=130;packet[2]=1;packet[3]=0xfe;packet[5]=6;packet[6]=64+24;
        packet[68]=108;
        memcpy(packet+82,b,48);
        if(i==0) packet[10]=2;
        d[1]=0xc0820000;
        assert(!soc1_collect(&a,0x421,&list) && list.count==(i!=0));
        assert(d[1]==0x10000000 && regs[0x408/4]==k);
    }
    assert(list.ap[0].ssid[2]=='b' && list.ap[0].channel==6 && list.ap[0].rcpi==108);
    stream=1;
    announce(regs[0x408/4]+1,99);
    assert(!soc1_discover(&s,42,0x421,20000,&list,wait_for_dma));
    assert(list.count==3 && !remaining);
    assert(list.ap[0].ssid[0]==1 && list.ap[1].ssid[0]==3 && list.ap[2].ssid[0]==2);
    struct soc1_channels mixed={33,1,{1,2,3,4,5,6,7,8,9,10,11,12,13,14,
        36,40,48,52,56,60,64,100,104,108,112,116,120,124,128,132,136,140,165}};
    dual=1;
    mixed.band5=0;
    assert(soc1_discover_channels(&s,43,&mixed,50000,&list,wait_for_dma)<0);
    mixed.band5=1;
    mixed.channel[0]=36;
    assert(soc1_discover_channels(&s,43,&mixed,50000,&list,wait_for_dma)<0);
    mixed.channel[0]=37;
    assert(soc1_discover_channels(&s,43,&mixed,50000,&list,wait_for_dma)<0);
    mixed.channel[0]=1;
    assert(!soc1_discover_channels(&s,43,&mixed,50000,&list,wait_for_dma));
    assert(list.count==2 && list.ap[0].channel==36 && list.ap[1].channel==165);
    assert(list.ap[0].rcpi==255 && !remaining);
    puts("PASS dual-band passive scan, extended list, RCPI, invalid, duplicate and excluded channels");
    struct scan_endpoint e={0};
    struct scan_worker worker={.radio=&s,.endpoint=&e,.region=mixed,.wait_us=wait_for_dma};
    assert(r1_scan_step(&worker)<0 && !scan_fresh(&e,scan_time()));
    worker.caps.band5=1;
    assert(!r1_scan_step(&worker) && scan_fresh(&e,scan_time()));
    assert(!scan_fresh(&e,scan_time()+3000));
    assert(scan_claim(&e,SCAN_IDLE,SCAN_REQUEST) && !scan_claim(&e,SCAN_IDLE,SCAN_REQUEST));
    assert(r1_scan_step(&worker)==1 && e.state==SCAN_RESULTS && e.result.count==2);
    scan_abandon(&e);
    assert(!e.result.count && e.state==SCAN_IDLE);
    assert(scan_claim(&e,SCAN_IDLE,SCAN_REQUEST) && !r1_scan_step(&worker) && e.state==SCAN_ERROR);
    scan_abandon(&e);
    worker.next_scan=0;cancel=&e;
    assert(scan_claim(&e,SCAN_IDLE,SCAN_REQUEST) && r1_scan_step(&worker)==1);
    assert(e.state==SCAN_IDLE && !e.result.count && !a.poisoned);
    cancel=NULL;
    puts("PASS scan service, radio capability, stale heartbeat, double tap, rate limit and exit mid-scan");
    dual=0;stream=0;fault=1;
    /* Firmware ran out of time after two of three channels. */
    assert(!soc1_discover(&s,0,0x421,20000,&list,NULL) && !a.poisoned && !list.count);
    fault=2;
    struct soc1_networks previous=list;
    assert(soc1_discover(&s,0,0x421,20000,&list,NULL)<0 && a.poisoned);
    assert(!memcmp(&list,&previous,sizeof list));
    puts("PASS one scan spanning 300 announcements, stale exclusion, queue drain and atomic results");
    puts("PASS 300 RX0 frames, optional groups, CRC rejection, BSSID deduplication and wrap");
    puts("PASS 300 passive scans, channel mask, stale token, short and impossible completion, binary SSID and malformed beacons");
}
